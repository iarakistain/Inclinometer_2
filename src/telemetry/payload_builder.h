/**
 * @file payload_builder.h
 * @brief Constructs JSON payloads for Notecard status and event notes.
 *
 * Two payload types are built:
 *
 * 1. **Status Note** (NOTECARD_STATUS_NOTE / "status.qo"):
 *    Transmitted on every periodic RTC wake-up.  Contains:
 *    - Firmware version and device UID
 *    - Tilt angles (filtered + temp-compensated, X and Y)
 *    - Temperature and humidity (SHT40)
 *    - Battery voltage and SoC percent
 *    - Filter state and alarm flags
 *    - Uptime counter
 *
 * 2. **Event Note** (NOTECARD_EVENT_NOTE / "event.qo"):
 *    Transmitted immediately on acceleration/vibration wake.  Contains:
 *    - Event timestamp (approximate – from RTC or millis)
 *    - Wake-source flags
 *    - LIS2DW12 wake-up axis and peak acceleration
 *    - Tilt at time of event (pre-event snapshot)
 *    - Event severity classification
 *    - Battery snapshot
 *
 * The Notecard JSON API is used: payloads are serialised with a minimal
 * hand-written JSON builder to avoid heap allocation overhead from a full
 * JSON library.  Maximum payload size is bounded by PAYLOAD_MAX_BYTES.
 */

#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <stdbool.h>
#include "../config/config.h"
#include "../filter/adaptive_filter.h"
#include "../sensors/sht40.h"
#include "../sensors/lis2dw12.h"
#include "../power/power_manager.h"
#include "../hal/hal_stm32.h"

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------
#define PAYLOAD_MAX_BYTES   512u  ///< Maximum JSON payload size (bytes)

// ---------------------------------------------------------------------------
// Event severity
// ---------------------------------------------------------------------------

typedef enum {
    SEVERITY_INFO    = 0,  ///< Normal periodic report
    SEVERITY_LOW     = 1,  ///< Minor vibration / below primary threshold
    SEVERITY_MEDIUM  = 2,  ///< Significant vibration
    SEVERITY_HIGH    = 3,  ///< Strong event (> 2× wake threshold)
    SEVERITY_ALARM   = 4,  ///< Tilt threshold exceeded (potential damage)
} EventSeverity_t;

// ---------------------------------------------------------------------------
// Tilt alarm state
// ---------------------------------------------------------------------------

/**
 * @brief Evaluate whether the current tilt represents an alarm condition.
 *
 * Thresholds are loaded from NvmConfig and default to compile-time values.
 */
struct TiltAlarm {
    bool    x_alarm;          ///< X-tilt exceeded alarm threshold
    bool    y_alarm;          ///< Y-tilt exceeded alarm threshold
    float   x_threshold_deg;  ///< Active X threshold
    float   y_threshold_deg;  ///< Active Y threshold
};

// ---------------------------------------------------------------------------
// Payload builder class
// ---------------------------------------------------------------------------

/**
 * @brief Builds Notecard JSON payloads for status and event notes.
 */
class PayloadBuilder {
public:
    PayloadBuilder();

    /**
     * @brief Set the device UID string (from hal_get_uid_hex).
     * @param uid  Null-terminated 24-character hex string.
     */
    void setDeviceUID(const char *uid);

    /**
     * @brief Set tilt alarm thresholds.
     * @param x_deg  Alarm threshold for X-axis (degrees).
     * @param y_deg  Alarm threshold for Y-axis (degrees).
     */
    void setAlarmThresholds(float x_deg, float y_deg);

    /**
     * @brief Build a periodic status JSON payload.
     *
     * @param filter   FilterResult from the last measurement cycle.
     * @param env      SHT40 measurement (temperature + humidity).
     * @param batt     Battery status snapshot.
     * @param uptime_s System uptime in seconds.
     * @param buf      Output buffer (must be >= PAYLOAD_MAX_BYTES bytes).
     * @param buf_len  Size of output buffer.
     * @return         Number of bytes written (not including null terminator),
     *                 or 0 on error.
     */
    uint16_t buildStatusPayload(const FilterResult       &filter,
                                const SHT40_Measurement  &env,
                                const BatteryStatus      &batt,
                                uint32_t                  uptime_s,
                                char                     *buf,
                                uint16_t                  buf_len);

    /**
     * @brief Build a vibration/event JSON payload.
     *
     * @param evt      LIS2DW12 wake event details.
     * @param tilt_x   Tilt X-angle at time of event (degrees).
     * @param tilt_y   Tilt Y-angle at time of event (degrees).
     * @param batt     Battery status snapshot.
     * @param severity Computed event severity.
     * @param buf      Output buffer (must be >= PAYLOAD_MAX_BYTES bytes).
     * @param buf_len  Size of output buffer.
     * @return         Number of bytes written, or 0 on error.
     */
    uint16_t buildEventPayload(const LIS2DW12_WakeEvent &evt,
                               float                     tilt_x,
                               float                     tilt_y,
                               const BatteryStatus      &batt,
                               EventSeverity_t           severity,
                               char                     *buf,
                               uint16_t                  buf_len);

    /**
     * @brief Classify event severity from peak acceleration.
     *
     * @param peak_g    Peak acceleration magnitude (g).
     * @param tilt_x    Current X tilt (degrees).
     * @param tilt_y    Current Y tilt (degrees).
     * @param alarm     Tilt alarm state.
     * @return Severity level.
     */
    EventSeverity_t classifySeverity(float           peak_g,
                                     float           tilt_x,
                                     float           tilt_y,
                                     const TiltAlarm &alarm);

    /**
     * @brief Evaluate tilt alarm state from current filtered angles.
     * @param tilt_x_deg  Filtered X tilt (degrees).
     * @param tilt_y_deg  Filtered Y tilt (degrees).
     * @return Populated TiltAlarm struct.
     */
    TiltAlarm evaluateAlarm(float tilt_x_deg, float tilt_y_deg) const;

    /** @return Pointer to static string for severity name. */
    static const char *severityStr(EventSeverity_t s);

private:
    char  _uid[25];
    float _alarm_x_deg;
    float _alarm_y_deg;

    // Minimal JSON builder helpers
    static int appendf(char *buf, uint16_t remaining, const char *fmt, ...);
};
