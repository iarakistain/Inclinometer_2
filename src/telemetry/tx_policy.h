/**
 * @file tx_policy.h
 * @brief Transmission policy — decides when and how often to send notes.
 *
 * Policies implemented:
 *   1. **Periodic**: Transmit status note every PERIODIC_WAKEUP_INTERVAL_S.
 *      Always enabled; backoff logic prevents flooding if Notecard is busy.
 *
 *   2. **Event-triggered**: Transmit immediately on vibration/tilt alarm.
 *      Rate-limited by MIN_EVENT_INTERVAL_MS to prevent rapid successive
 *      transmissions from high-frequency vibration.
 *
 *   3. **Low-battery**: On critical battery, suppress all non-critical notes
 *      and send a single low-battery alert before sleeping indefinitely.
 *
 *   4. **Batching** (compile-time optional, FEATURE_EVENT_BATCHING):
 *      Collect up to TX_BATCH_SIZE event notes and send in one Notecard
 *      session to reduce modem on-time.
 *
 * The policy does NOT directly call Notecard; it returns a TxDecision_t
 * that the scheduler uses to invoke the appropriate transport function.
 */

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "../config/config.h"
#include "../power/power_manager.h"
#include "../telemetry/payload_builder.h"

// ---------------------------------------------------------------------------
// Decision type
// ---------------------------------------------------------------------------

typedef enum {
    TX_NONE        = 0,   ///< No transmission this cycle
    TX_STATUS      = 1,   ///< Transmit periodic status note
    TX_EVENT       = 2,   ///< Transmit vibration event note
    TX_LOW_BATT    = 3,   ///< Transmit low-battery alert
    TX_ALARM       = 4,   ///< Transmit tilt alarm note
} TxDecision_t;

// ---------------------------------------------------------------------------
// Transmission policy class
// ---------------------------------------------------------------------------

/**
 * @brief Evaluates transmission policy and enforces rate limiting.
 *
 * Usage:
 * @code
 *   TxPolicy policy;
 *   policy.begin();
 *
 *   // On each wake cycle:
 *   TxDecision_t d = policy.evaluate(wake_source, batt, alarm);
 *   if (d != TX_NONE) {
 *       notecard_send(d, payload);
 *       policy.notifyTxComplete(d, success);
 *   }
 * @endcode
 */
class TxPolicy {
public:
    TxPolicy();

    /**
     * @brief Reset policy state (call once in setup()).
     */
    void begin(void);

    /**
     * @brief Evaluate the transmission decision for the current wake cycle.
     *
     * @param wake_source   HAL wake source bitmask.
     * @param batt          Current battery status.
     * @param alarm         Current tilt alarm state.
     * @param event_present true if a vibration event was detected this cycle.
     * @return              What type of note to transmit (or TX_NONE).
     */
    TxDecision_t evaluate(WakeSource_t         wake_source,
                          const BatteryStatus &batt,
                          const TiltAlarm     &alarm,
                          bool                 event_present);

    /**
     * @brief Notify the policy that a transmission attempt completed.
     *
     * Updates internal counters and resets retry state on success.
     *
     * @param decision  The TxDecision_t that was executed.
     * @param success   true if Notecard accepted the note.
     */
    void notifyTxComplete(TxDecision_t decision, bool success);

    /**
     * @brief Apply runtime configuration updates from OTA config.
     *
     * @param periodic_enabled   true to enable periodic transmissions.
     * @param event_enabled      true to enable event-triggered transmissions.
     * @param min_event_ms       Minimum milliseconds between event transmissions.
     */
    void applyConfig(bool     periodic_enabled,
                     bool     event_enabled,
                     uint32_t min_event_ms);

    /** @return Total successful transmissions since boot. */
    uint32_t getTxCount(void) const;

    /** @return Total failed transmission attempts since boot. */
    uint32_t getErrorCount(void) const;

    /** @return true if the low-battery alert has already been sent. */
    bool lowBattAlertSent(void) const;

private:
    bool     _periodic_enabled;
    bool     _event_enabled;
    uint32_t _min_event_ms;

    uint32_t _last_event_tx_ms;   ///< millis() timestamp of last event TX
    uint32_t _tx_count;
    uint32_t _err_count;
    uint8_t  _retry_count;
    bool     _low_batt_sent;

    bool isEventRateLimited(void) const;
};
