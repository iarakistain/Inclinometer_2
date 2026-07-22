/**
 * @file scheduler.cpp
 * @brief State machine / scheduler implementation.
 *
 * All state transitions are logged to the debug UART when
 * FEATURE_SERIAL_DEBUG is enabled.
 *
 * Error handling:
 *   Any critical initialisation failure transitions to STATE_ERROR, which
 *   blinks the LED and then intentionally fails to feed the watchdog,
 *   causing a hardware reset.  This prevents silent failure where the
 *   device continues sleeping without ever transmitting valid data.
 */

#include "scheduler.h"
#include "../config/pins.h"
#include <string.h>

// ---------------------------------------------------------------------------
// Static members
// ---------------------------------------------------------------------------
volatile bool Scheduler::s_accel_fired = false;

// ---------------------------------------------------------------------------
Scheduler::Scheduler()
    : _state(STATE_BOOT)
    , _boot_ms(0)
    , _last_periodic_ms(0)
    , _event_pending(false)
{
    memset(_uid, 0, sizeof(_uid));
    memset(&_last_wake_evt, 0, sizeof(_last_wake_evt));
    memset(&_last_filter,   0, sizeof(_last_filter));
    memset(&_last_env,      0, sizeof(_last_env));
    memset(&_last_batt,     0, sizeof(_last_batt));
}

// ---------------------------------------------------------------------------
void Scheduler::_accelISR(void) {
    s_accel_fired = true;
}

// ---------------------------------------------------------------------------
void Scheduler::setup(void) {
    _boot_ms = millis();

    // 1. HAL
    hal_init();

#if FEATURE_WATCHDOG
    hal_watchdog_init(WATCHDOG_TIMEOUT_MS);
#endif

    hal_watchdog_feed();

    // 2. I2C
    Wire.begin();
    Wire.setClock(400000);

    // 3. Sensors
    if (!initSensors()) {
        transitionTo(STATE_ERROR);
        return;
    }
    hal_watchdog_feed();

    // 4. Load NVM config
    loadConfig();
    hal_watchdog_feed();

    // 5. Notecard
    NotecardStatus_t nc = notecard_init();
#if FEATURE_SERIAL_DEBUG
    DEBUG_SERIAL.print(F("[SCHED] Notecard init: "));
    DEBUG_SERIAL.println(notecard_status_str(nc));
#endif
    (void)nc;
    hal_watchdog_feed();

    // 6. Optional boot-time config sync (skips if Notecard not connected)
    if (_cfg.tx_periodic_enabled) {
        handleConfigSync();
    }
    hal_watchdog_feed();

    // 7. Arm accel interrupt
    if (PIN_VALID(PIN_LIS2DW12_INT1)) {
        hal_register_wake_pin(PIN_LIS2DW12_INT1, RISING,
                              WAKE_SOURCE_ACCEL, _accelISR);
    }

    // 8. Filter init
    _filter.begin();
    _filter.setTempCompCoeffs(_cfg.temp_comp_ref_c,
                               _cfg.temp_comp_a,
                               _cfg.temp_comp_b);

    // 9. Payload builder setup
    hal_get_uid_hex(_uid);
    _payload.setDeviceUID(_uid);
    _payload.setAlarmThresholds(_cfg.alarm_tilt_x_deg,
                                 _cfg.alarm_tilt_y_deg);

    // 10. TX policy setup
    _txpolicy.begin();
    _txpolicy.applyConfig(_cfg.tx_periodic_enabled,
                           _cfg.tx_event_enabled,
                           _cfg.min_event_interval_ms);

    // 11. Power manager
    _pm.begin(&_incl, &_accel, &_sht);

    // 12. RTC wakeup arm
    hal_rtc_set_wakeup(_cfg.periodic_interval_s);

#if FEATURE_SERIAL_DEBUG
    DEBUG_SERIAL.print(F("[SCHED] Boot complete. UID: "));
    DEBUG_SERIAL.println(_uid);
    DEBUG_SERIAL.print(F("[SCHED] FW: "));
    DEBUG_SERIAL.println(F(FW_VERSION_STR));
#endif

    transitionTo(STATE_SLEEP);
}

// ---------------------------------------------------------------------------
void Scheduler::run(void) {
    hal_watchdog_feed();

    switch (_state) {
        case STATE_SLEEP: {
            // Prepare and enter low-power sleep
            _pm.prepareForSleep();
            WakeSource_t ws = hal_sleep_until_wake();
            _pm.resumeFromSleep();
            transitionTo(STATE_WAKE);
            handleWake(ws);
            break;
        }

        case STATE_WAKE:
            // handleWake transitions to MEASURE / EVENT_CAPTURE / SLEEP
            break;

        case STATE_MEASURE:
            handleMeasure();
            break;

        case STATE_EVENT_CAPTURE:
            handleEventCapture();
            break;

        case STATE_TRANSMIT:
            // Handled within handleMeasure/handleEventCapture
            transitionTo(STATE_SLEEP);
            break;

        case STATE_CONFIG_SYNC:
            handleConfigSync();
            transitionTo(STATE_SLEEP);
            break;

        case STATE_ERROR:
            handleError();
            break;

        default:
            transitionTo(STATE_SLEEP);
            break;
    }
}

// ---------------------------------------------------------------------------
void Scheduler::handleBoot(void) {
    // Setup handles boot; this is a no-op fallback
}

// ---------------------------------------------------------------------------
void Scheduler::handleWake(WakeSource_t src) {
#if FEATURE_SERIAL_DEBUG
    DEBUG_SERIAL.print(F("[SCHED] Wake: "));
    DEBUG_SERIAL.println(hal_wake_source_str(src));
#endif

    // Check if accel interrupt fired
    bool accel_wake = (s_accel_fired || (src & WAKE_SOURCE_ACCEL));
    if (accel_wake) {
        s_accel_fired = false;
        _event_pending = true;
        transitionTo(STATE_EVENT_CAPTURE);
    } else {
        _event_pending = false;
        transitionTo(STATE_MEASURE);
    }
}

// ---------------------------------------------------------------------------
void Scheduler::handleMeasure(void) {
    hal_watchdog_feed();

    // Sensor acquisition
    IIS2ICLX_TiltResult tilt = _incl.measureTilt();
    hal_watchdog_feed();

    SHT40_Measurement env = _sht.measure();
    hal_watchdog_feed();

    _last_batt = _pm.measureBattery();
    hal_watchdog_feed();

    // Adaptive filter update
    // For motion_mg: use a snapshot from LIS2DW12 (quick single read)
    float motion_mg = 0.0f;
    {
        LIS2DW12_AccelSample asample;
        if (_accel.readAccel(asample)) {
            // Compute magnitude deviation from 1g (static reference)
            float mag = sqrtf(asample.x_g * asample.x_g +
                              asample.y_g * asample.y_g +
                              asample.z_g * asample.z_g);
            motion_mg = fabsf(mag - 1.0f) * 1000.0f;  // deviation in mg
        }
    }
    hal_watchdog_feed();

    _last_filter = _filter.update(
        tilt.valid ? tilt.tilt_x_deg : _last_filter.tilt_x_deg,
        tilt.valid ? tilt.tilt_y_deg : _last_filter.tilt_y_deg,
        env.valid  ? env.temperature_c : _cfg.temp_comp_ref_c,
        motion_mg
    );
    _last_env = env;

#if FEATURE_SERIAL_DEBUG
    DEBUG_SERIAL.print(F("[MEAS] Tilt X="));
    DEBUG_SERIAL.print(_last_filter.tilt_x_comp_deg, 3);
    DEBUG_SERIAL.print(F("° Y="));
    DEBUG_SERIAL.print(_last_filter.tilt_y_comp_deg, 3);
    DEBUG_SERIAL.print(F("° T="));
    DEBUG_SERIAL.print(env.valid ? env.temperature_c : -999.0f, 1);
    DEBUG_SERIAL.print(F("°C Batt="));
    DEBUG_SERIAL.print(_last_batt.valid ? _last_batt.voltage_mv : 0.0f, 0);
    DEBUG_SERIAL.println(F("mV"));
#endif

    // Determine transmission decision
    TiltAlarm alarm = _payload.evaluateAlarm(
        _last_filter.tilt_x_comp_deg, _last_filter.tilt_y_comp_deg);

    TxDecision_t decision = _txpolicy.evaluate(
        WAKE_SOURCE_RTC, _last_batt, alarm, false);

    if (decision != TX_NONE) {
        handleTransmit(decision);
    }

    // Config sync every periodic wake
    handleConfigSync();

    transitionTo(STATE_SLEEP);
}

// ---------------------------------------------------------------------------
void Scheduler::handleEventCapture(void) {
    hal_watchdog_feed();

    // Read wake-up source register
    bool valid = _accel.readWakeEvent(_last_wake_evt);

    // Short burst capture (optional)
    static LIS2DW12_AccelSample burst[8];
    uint16_t n = _accel.burstCapture(burst, 8);
    (void)n;  // burst data could be included in future extended payloads

    hal_watchdog_feed();

    // Also get a fresh tilt snapshot for the event payload
    IIS2ICLX_TiltResult tilt = _incl.measureTilt();
    if (tilt.valid) {
        // Quick filter update (not a full periodic update)
        _last_filter = _filter.update(
            tilt.tilt_x_deg, tilt.tilt_y_deg,
            _last_env.valid ? _last_env.temperature_c : _cfg.temp_comp_ref_c,
            _last_wake_evt.peak_accel_g * 1000.0f
        );
    }
    hal_watchdog_feed();

    // Battery
    _last_batt = _pm.measureBattery();

    // Compute severity
    TiltAlarm alarm = _payload.evaluateAlarm(
        _last_filter.tilt_x_comp_deg, _last_filter.tilt_y_comp_deg);
    EventSeverity_t sev = _payload.classifySeverity(
        _last_wake_evt.peak_accel_g,
        _last_filter.tilt_x_comp_deg,
        _last_filter.tilt_y_comp_deg,
        alarm);

#if FEATURE_SERIAL_DEBUG
    DEBUG_SERIAL.print(F("[EVT] Wake axes: X="));
    DEBUG_SERIAL.print(_last_wake_evt.wake_x);
    DEBUG_SERIAL.print(F(" Y="));
    DEBUG_SERIAL.print(_last_wake_evt.wake_y);
    DEBUG_SERIAL.print(F(" Z="));
    DEBUG_SERIAL.print(_last_wake_evt.wake_z);
    DEBUG_SERIAL.print(F(" Peak="));
    DEBUG_SERIAL.print(_last_wake_evt.peak_accel_g, 3);
    DEBUG_SERIAL.print(F("g Sev="));
    DEBUG_SERIAL.println(PayloadBuilder::severityStr(sev));
#endif

    // Transmit event note
    TxDecision_t decision = _txpolicy.evaluate(
        WAKE_SOURCE_ACCEL, _last_batt, alarm, true);

    if (decision != TX_NONE) {
        handleTransmit(decision);
    }

    transitionTo(STATE_SLEEP);
}

// ---------------------------------------------------------------------------
void Scheduler::handleTransmit(TxDecision_t decision) {
    hal_watchdog_feed();

    char buf[PAYLOAD_MAX_BYTES];
    uint16_t len = 0;
    const char *note_file = nullptr;

    switch (decision) {
        case TX_STATUS:
        case TX_LOW_BATT: {
            note_file = NOTECARD_STATUS_NOTE;
            uint32_t uptime = (millis() - _boot_ms) / 1000UL;
            len = _payload.buildStatusPayload(
                _last_filter, _last_env, _last_batt, uptime, buf, sizeof(buf));
            break;
        }

        case TX_EVENT:
        case TX_ALARM: {
            note_file = NOTECARD_EVENT_NOTE;
            TiltAlarm alarm = _payload.evaluateAlarm(
                _last_filter.tilt_x_comp_deg, _last_filter.tilt_y_comp_deg);
            EventSeverity_t sev = _payload.classifySeverity(
                _last_wake_evt.peak_accel_g,
                _last_filter.tilt_x_comp_deg,
                _last_filter.tilt_y_comp_deg, alarm);
            len = _payload.buildEventPayload(
                _last_wake_evt,
                _last_filter.tilt_x_comp_deg,
                _last_filter.tilt_y_comp_deg,
                _last_batt, sev, buf, sizeof(buf));
            break;
        }

        default:
            return;
    }

    if (len == 0 || !note_file) {
        _txpolicy.notifyTxComplete(decision, false);
        return;
    }

    bool sync_now = (decision == TX_ALARM || decision == TX_LOW_BATT);
    NotecardStatus_t rc = notecard_send_note(note_file, buf, sync_now);
    bool success = (rc == NOTECARD_OK);
    _txpolicy.notifyTxComplete(decision, success);

#if FEATURE_SERIAL_DEBUG
    DEBUG_SERIAL.print(F("[TX] Note="));
    DEBUG_SERIAL.print(note_file);
    DEBUG_SERIAL.print(F(" rc="));
    DEBUG_SERIAL.println(notecard_status_str(rc));
#endif

    // Retry on failure (up to TX_POLICY_RETRY_COUNT times)
    if (!success) {
        for (uint8_t r = 0; r < TX_POLICY_RETRY_COUNT && !success; r++) {
            hal_delay_ms(TX_POLICY_BACKOFF_MS);
            hal_watchdog_feed();
            rc = notecard_send_note(note_file, buf, sync_now);
            success = (rc == NOTECARD_OK);
        }
    }
}

// ---------------------------------------------------------------------------
void Scheduler::handleConfigSync(void) {
    if (!_cfgsync.getConfig()) {
        _cfgsync.begin(&_cfg);
    }
    bool updated = _cfgsync.syncFromNotehub();
    if (updated) {
        applyRuntimeConfig();
    }
}

// ---------------------------------------------------------------------------
void Scheduler::handleError(void) {
    // Blink LED fast 10× then let watchdog reset
    for (uint8_t i = 0; i < 20; i++) {
        if (PIN_VALID(PIN_STATUS_LED)) {
            digitalWrite(PIN_STATUS_LED, i % 2);
        }
        delay(200);
        // Intentionally NOT feeding watchdog here
    }
    // If watchdog is disabled, force a reset
    hal_system_reset();
}

// ---------------------------------------------------------------------------
void Scheduler::transitionTo(SystemState_t next) {
#if FEATURE_SERIAL_DEBUG
    if (_state != next) {
        static const char * const state_names[] = {
            "BOOT","SLEEP","WAKE","MEASURE","EVENT_CAPTURE",
            "TRANSMIT","CONFIG_SYNC","ERROR"
        };
        if (static_cast<uint8_t>(next) < 8) {
            DEBUG_SERIAL.print(F("[STATE] "));
            DEBUG_SERIAL.println(state_names[static_cast<uint8_t>(next)]);
        }
    }
#endif
    _state = next;
}

// ---------------------------------------------------------------------------
SystemState_t Scheduler::getState(void) const { return _state; }

uint32_t Scheduler::getUptimeSeconds(void) const {
    return (millis() - _boot_ms) / 1000UL;
}

// ---------------------------------------------------------------------------
bool Scheduler::initSensors(void) {
    bool ok = true;

    // IIS2ICLX inclinometer
    if (!_incl.begin(&Wire, IIS2ICLX_I2C_ADDR)) {
#if FEATURE_SERIAL_DEBUG
        DEBUG_SERIAL.println(F("[SENSOR] IIS2ICLX not found!"));
#endif
        ok = false;
    }

    // LIS2DW12 accelerometer
    if (!_accel.begin(&Wire, LIS2DW12_I2C_ADDR)) {
#if FEATURE_SERIAL_DEBUG
        DEBUG_SERIAL.println(F("[SENSOR] LIS2DW12 not found!"));
#endif
        ok = false;
    } else {
        _accel.configureWakeInterrupt();
    }

    // SHT40 temperature
    if (!_sht.begin(&Wire, SHT40_I2C_ADDR)) {
#if FEATURE_SERIAL_DEBUG
        DEBUG_SERIAL.println(F("[SENSOR] SHT40 not found!"));
#endif
        // SHT40 failure is non-fatal; continue without temperature
    }

    return ok;
}

// ---------------------------------------------------------------------------
bool Scheduler::loadConfig(void) {
    config_set_defaults(&_cfg);

#if FEATURE_NVM_CONFIG
    if (nvm_has_valid_config(sizeof(RuntimeConfig))) {
        if (nvm_load(reinterpret_cast<uint8_t *>(&_cfg), sizeof(RuntimeConfig))) {
#if FEATURE_SERIAL_DEBUG
            DEBUG_SERIAL.println(F("[CFG] Loaded from NVM"));
#endif
            _cfgsync.begin(&_cfg);
            return true;
        }
    }
#endif

#if FEATURE_SERIAL_DEBUG
    DEBUG_SERIAL.println(F("[CFG] Using defaults"));
#endif
    _cfgsync.begin(&_cfg);
    return false;
}

// ---------------------------------------------------------------------------
void Scheduler::applyRuntimeConfig(void) {
    _filter.setTempCompCoeffs(_cfg.temp_comp_ref_c,
                               _cfg.temp_comp_a,
                               _cfg.temp_comp_b);
    _payload.setAlarmThresholds(_cfg.alarm_tilt_x_deg,
                                 _cfg.alarm_tilt_y_deg);
    _txpolicy.applyConfig(_cfg.tx_periodic_enabled,
                           _cfg.tx_event_enabled,
                           _cfg.min_event_interval_ms);
    // Re-arm RTC if interval changed
    hal_rtc_set_wakeup(_cfg.periodic_interval_s);

#if FEATURE_SERIAL_DEBUG
    DEBUG_SERIAL.println(F("[CFG] Runtime config applied"));
#endif
}
