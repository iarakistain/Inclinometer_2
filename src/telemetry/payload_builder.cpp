/**
 * @file payload_builder.cpp
 * @brief JSON payload builder implementation.
 *
 * Uses snprintf-based hand-rolled JSON to avoid heap allocations.
 * All string operations are bounded by buf_len to prevent overflow.
 */

#include "payload_builder.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

// ---------------------------------------------------------------------------
PayloadBuilder::PayloadBuilder()
    : _alarm_x_deg(90.0f)
    , _alarm_y_deg(90.0f)
{
    memset(_uid, 0, sizeof(_uid));
    strncpy(_uid, "UNKNOWN", sizeof(_uid) - 1);
}

// ---------------------------------------------------------------------------
void PayloadBuilder::setDeviceUID(const char *uid) {
    if (uid) strncpy(_uid, uid, sizeof(_uid) - 1);
}

// ---------------------------------------------------------------------------
void PayloadBuilder::setAlarmThresholds(float x_deg, float y_deg) {
    _alarm_x_deg = x_deg;
    _alarm_y_deg = y_deg;
}

// ---------------------------------------------------------------------------
uint16_t PayloadBuilder::buildStatusPayload(const FilterResult      &filter,
                                            const SHT40_Measurement &env,
                                            const BatteryStatus     &batt,
                                            uint32_t                 uptime_s,
                                            char                    *buf,
                                            uint16_t                 buf_len) {
    if (!buf || buf_len < 2) return 0;

    TiltAlarm alarm = evaluateAlarm(filter.tilt_x_comp_deg, filter.tilt_y_comp_deg);

    int n = snprintf(buf, buf_len,
        "{"
        "\"fw\":\"%s\","
        "\"uid\":\"%s\","
        "\"tilt_x\":%.3f,"
        "\"tilt_y\":%.3f,"
        "\"tilt_xc\":%.3f,"
        "\"tilt_yc\":%.3f,"
        "\"temp\":%.2f,"
        "\"hum\":%.1f,"
        "\"batt_mv\":%.0f,"
        "\"batt_pct\":%u,"
        "\"filt_state\":%u,"
        "\"filt_alpha\":%.3f,"
        "\"alarm_x\":%s,"
        "\"alarm_y\":%s,"
        "\"uptime\":%lu"
        "}",
        FW_VERSION_STR,
        _uid,
        static_cast<double>(filter.tilt_x_deg),
        static_cast<double>(filter.tilt_y_deg),
        static_cast<double>(filter.tilt_x_comp_deg),
        static_cast<double>(filter.tilt_y_comp_deg),
        static_cast<double>(env.valid ? env.temperature_c : -999.0f),
        static_cast<double>(env.valid ? env.humidity_pct  :    0.0f),
        static_cast<double>(batt.valid ? batt.voltage_mv : 0.0f),
        static_cast<unsigned>(batt.valid ? batt.percent : 0),
        static_cast<unsigned>(filter.state),
        static_cast<double>(filter.alpha),
        alarm.x_alarm ? "true" : "false",
        alarm.y_alarm ? "true" : "false",
        static_cast<unsigned long>(uptime_s)
    );

    if (n < 0 || static_cast<uint16_t>(n) >= buf_len) return 0;
    return static_cast<uint16_t>(n);
}

// ---------------------------------------------------------------------------
uint16_t PayloadBuilder::buildEventPayload(const LIS2DW12_WakeEvent &evt,
                                           float                     tilt_x,
                                           float                     tilt_y,
                                           const BatteryStatus      &batt,
                                           EventSeverity_t           severity,
                                           char                     *buf,
                                           uint16_t                  buf_len) {
    if (!buf || buf_len < 2) return 0;

    int n = snprintf(buf, buf_len,
        "{"
        "\"fw\":\"%s\","
        "\"uid\":\"%s\","
        "\"type\":\"vibration\","
        "\"severity\":\"%s\","
        "\"sev_code\":%u,"
        "\"wake_x\":%s,"
        "\"wake_y\":%s,"
        "\"wake_z\":%s,"
        "\"ff\":%s,"
        "\"peak_g\":%.3f,"
        "\"tilt_x\":%.3f,"
        "\"tilt_y\":%.3f,"
        "\"batt_mv\":%.0f,"
        "\"batt_pct\":%u,"
        "\"raw_src\":%u"
        "}",
        FW_VERSION_STR,
        _uid,
        severityStr(severity),
        static_cast<unsigned>(severity),
        evt.wake_x    ? "true" : "false",
        evt.wake_y    ? "true" : "false",
        evt.wake_z    ? "true" : "false",
        evt.free_fall ? "true" : "false",
        static_cast<double>(evt.peak_accel_g),
        static_cast<double>(tilt_x),
        static_cast<double>(tilt_y),
        static_cast<double>(batt.valid ? batt.voltage_mv : 0.0f),
        static_cast<unsigned>(batt.valid ? batt.percent : 0),
        static_cast<unsigned>(evt.raw_src)
    );

    if (n < 0 || static_cast<uint16_t>(n) >= buf_len) return 0;
    return static_cast<uint16_t>(n);
}

// ---------------------------------------------------------------------------
EventSeverity_t PayloadBuilder::classifySeverity(float           peak_g,
                                                  float           tilt_x,
                                                  float           tilt_y,
                                                  const TiltAlarm &alarm) {
    if (alarm.x_alarm || alarm.y_alarm) return SEVERITY_ALARM;

    float threshold_g = static_cast<float>(LIS2DW12_WAKE_THRESHOLD_MG) / 1000.0f;

    if (peak_g > 4.0f * threshold_g)  return SEVERITY_HIGH;
    if (peak_g > 2.0f * threshold_g)  return SEVERITY_MEDIUM;
    if (peak_g > threshold_g)         return SEVERITY_LOW;
    return SEVERITY_INFO;
}

// ---------------------------------------------------------------------------
TiltAlarm PayloadBuilder::evaluateAlarm(float tilt_x_deg,
                                         float tilt_y_deg) const {
    TiltAlarm a;
    a.x_threshold_deg = _alarm_x_deg;
    a.y_threshold_deg = _alarm_y_deg;
    a.x_alarm = (fabsf(tilt_x_deg) > _alarm_x_deg);
    a.y_alarm = (fabsf(tilt_y_deg) > _alarm_y_deg);
    return a;
}

// ---------------------------------------------------------------------------
const char *PayloadBuilder::severityStr(EventSeverity_t s) {
    switch (s) {
        case SEVERITY_INFO:   return "info";
        case SEVERITY_LOW:    return "low";
        case SEVERITY_MEDIUM: return "medium";
        case SEVERITY_HIGH:   return "high";
        case SEVERITY_ALARM:  return "alarm";
        default:              return "unknown";
    }
}

// ---------------------------------------------------------------------------
// Private: bounded formatted append helper
// ---------------------------------------------------------------------------
int PayloadBuilder::appendf(char *buf, uint16_t remaining, const char *fmt, ...) {
    if (remaining == 0) return 0;
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf, remaining, fmt, args);
    va_end(args);
    return (n < 0 || static_cast<uint16_t>(n) >= remaining) ? -1 : n;
}
