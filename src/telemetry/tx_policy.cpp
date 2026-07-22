/**
 * @file tx_policy.cpp
 * @brief Transmission policy implementation.
 */

#include "tx_policy.h"
#include <Arduino.h>

// ---------------------------------------------------------------------------
TxPolicy::TxPolicy()
    : _periodic_enabled(TX_POLICY_PERIODIC_ENABLED != 0)
    , _event_enabled(TX_POLICY_EVENT_ENABLED != 0)
    , _min_event_ms(MIN_EVENT_INTERVAL_MS)
    , _last_event_tx_ms(0)
    , _tx_count(0)
    , _err_count(0)
    , _retry_count(0)
    , _low_batt_sent(false)
{}

// ---------------------------------------------------------------------------
void TxPolicy::begin(void) {
    _last_event_tx_ms = 0;
    _tx_count         = 0;
    _err_count        = 0;
    _retry_count      = 0;
    _low_batt_sent    = false;
}

// ---------------------------------------------------------------------------
TxDecision_t TxPolicy::evaluate(WakeSource_t         wake_source,
                                 const BatteryStatus &batt,
                                 const TiltAlarm     &alarm,
                                 bool                 event_present) {
    // Critical battery: send one alert then suppress further transmissions
    if (batt.valid && batt.critical) {
        if (!_low_batt_sent) {
            return TX_LOW_BATT;
        }
        return TX_NONE;  // Battery too low for further transmission
    }

    // Low battery: still transmit but with status note carrying low-battery flag
    // (handled by payload builder reading batt.low_battery flag)

    // Tilt alarm: highest priority event
    if (alarm.x_alarm || alarm.y_alarm) {
        return TX_ALARM;
    }

    // Event wake (vibration/motion) — rate-limited
    if (event_present && _event_enabled) {
        if (!isEventRateLimited()) {
            return TX_EVENT;
        }
    }

    // Periodic RTC wake
    if ((wake_source & WAKE_SOURCE_RTC) && _periodic_enabled) {
        return TX_STATUS;
    }

    return TX_NONE;
}

// ---------------------------------------------------------------------------
void TxPolicy::notifyTxComplete(TxDecision_t decision, bool success) {
    if (success) {
        _tx_count++;
        _retry_count = 0;

        if (decision == TX_EVENT || decision == TX_ALARM) {
            _last_event_tx_ms = millis();
        }
        if (decision == TX_LOW_BATT) {
            _low_batt_sent = true;
        }
    } else {
        _err_count++;
        _retry_count++;
    }
}

// ---------------------------------------------------------------------------
void TxPolicy::applyConfig(bool     periodic_enabled,
                            bool     event_enabled,
                            uint32_t min_event_ms) {
    _periodic_enabled = periodic_enabled;
    _event_enabled    = event_enabled;
    _min_event_ms     = (min_event_ms > 0) ? min_event_ms : MIN_EVENT_INTERVAL_MS;
}

// ---------------------------------------------------------------------------
uint32_t TxPolicy::getTxCount(void) const   { return _tx_count; }
uint32_t TxPolicy::getErrorCount(void) const { return _err_count; }
bool     TxPolicy::lowBattAlertSent(void) const { return _low_batt_sent; }

// ---------------------------------------------------------------------------
bool TxPolicy::isEventRateLimited(void) const {
    if (_last_event_tx_ms == 0) return false;  // Never sent — not rate limited
    return (millis() - _last_event_tx_ms) < _min_event_ms;
}
