/**
 * @file scheduler.h
 * @brief Event-driven scheduler and state machine for the SHM tilt sensor.
 *
 * The firmware is structured as a cooperative state machine with these states:
 *
 *  ┌──────────────┐      boot complete      ┌─────────────────┐
 *  │   BOOT       │ ─────────────────────▶  │   SLEEP         │
 *  └──────────────┘                         └─────────────────┘
 *                                                    │
 *                   ┌──────────────────────────────────────────────┐
 *                   │  wake interrupt                              │
 *                   ▼                                              │
 *          ┌────────────────┐         ┌────────────────────┐       │
 *          │  MEASURE       │ ──────▶ │   TRANSMIT         │ ──────┘
 *          └────────────────┘         └────────────────────┘
 *                   │
 *                   └──▶  EVENT_CAPTURE (if accel wake)
 *
 * See docs/STATE_MACHINE.md for the full state diagram.
 *
 * The Scheduler object owns all module instances and orchestrates
 * the full measurement → filter → transmit → sleep cycle.
 */

#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <stdbool.h>

#include "../config/config.h"
#include "../hal/hal_stm32.h"
#include "../sensors/iis2iclx.h"
#include "../sensors/lis2dw12.h"
#include "../sensors/sht40.h"
#include "../power/power_manager.h"
#include "../filter/adaptive_filter.h"
#include "../telemetry/payload_builder.h"
#include "../telemetry/tx_policy.h"
#include "../notecard/notecard_transport.h"
#include "../notecard/config_sync.h"
#include "../storage/nvm_config.h"
#include "../system/diagnostics.h"

// ---------------------------------------------------------------------------
// System state enumeration
// ---------------------------------------------------------------------------

typedef enum {
    STATE_BOOT          = 0,  ///< Initial boot and peripheral init
    STATE_SLEEP         = 1,  ///< Low-power STOP2 sleep
    STATE_WAKE          = 2,  ///< Processing wake event, deciding next action
    STATE_MEASURE       = 3,  ///< Acquiring sensor data
    STATE_EVENT_CAPTURE = 4,  ///< Capturing vibration burst after accel wake
    STATE_TRANSMIT      = 5,  ///< Building and sending Notecard note
    STATE_CONFIG_SYNC   = 6,  ///< Checking for OTA config updates
    STATE_ERROR         = 7,  ///< Unrecoverable error (will trigger watchdog reset)
} SystemState_t;

// ---------------------------------------------------------------------------
// Scheduler class
// ---------------------------------------------------------------------------

/**
 * @brief Top-level scheduler / state machine.
 *
 * Owns all module instances; call run() from loop() to execute the state
 * machine.  The scheduler is designed to return from run() after completing
 * the active work and entering sleep, making the Arduino loop() body as
 * minimal as:
 * @code
 *   void loop() { scheduler.run(); }
 * @endcode
 */
class Scheduler {
public:
    Scheduler();

    /**
     * @brief Perform one-time initialisation of all subsystems.
     *
     * Call once from Arduino setup().  Sequence:
     *   1. HAL init (clocks, GPIO, RTC, WDG)
     *   2. I2C init
     *   3. Sensor init (IIS2ICLX, LIS2DW12, SHT40)
     *   4. Load NVM config (or apply defaults)
     *   5. Notecard init + optional Notehub config sync
     *   6. Arm interrupt pins
     *   7. Filter init
     *   8. Transition to STATE_SLEEP
     */
    void setup(void);

    /**
     * @brief Execute one iteration of the state machine.
     *
     * Designed to be called from Arduino loop().  After completing a full
     * work cycle (measure → transmit), this function calls prepareForSleep()
     * and blocks in hal_sleep_until_wake(), returning only when a wake
     * interrupt fires.
     */
    void run(void);

    /** @return Current system state. */
    SystemState_t getState(void) const;

    /** @return System uptime in seconds (approximate). */
    uint32_t getUptimeSeconds(void) const;

private:
    // ---- Module instances (all stack-allocated, no heap) ----
    IIS2ICLX        _incl;
    LIS2DW12        _accel;
    SHT40           _sht;
    PowerManager    _pm;
    AdaptiveFilter  _filter;
    PayloadBuilder  _payload;
    TxPolicy        _txpolicy;
    ConfigSync      _cfgsync;
    RuntimeConfig   _cfg;

    // ---- State tracking ----
    SystemState_t   _state;
    uint32_t        _boot_ms;
    uint32_t        _last_periodic_ms;
    bool            _event_pending;
    LIS2DW12_WakeEvent _last_wake_evt;

    // ---- Cached sensor data ----
    FilterResult      _last_filter;
    SHT40_Measurement _last_env;
    BatteryStatus     _last_batt;

    // ---- Device UID ----
    char _uid[25];

    // ---- Private state handlers ----
    void handleBoot(void);
    void handleWake(WakeSource_t src);
    void handleMeasure(void);
    void handleEventCapture(void);
    void handleTransmit(TxDecision_t decision);
    void handleConfigSync(void);
    void handleError(void);

    void transitionTo(SystemState_t next);
    bool initSensors(void);
    bool loadConfig(void);
    void applyRuntimeConfig(void);

    // Interrupt service routine shim (accel wake)
    static void _accelISR(void);
    static volatile bool s_accel_fired;
};
