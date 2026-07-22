/**
 * @file config_sync.cpp
 * @brief OTA config synchronisation from Notehub inbound notes.
 *
 * JSON parsing uses a minimal key-value scanner (sscanf / strstr) to avoid
 * pulling in a full JSON library.  Keys are matched by exact name; order
 * in the JSON is irrelevant.  Only recognised keys are applied; others are
 * ignored silently.
 */

#include "config_sync.h"
#include "../notecard/notecard_transport.h"
#include "../storage/nvm_config.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>

// ---------------------------------------------------------------------------
// Default config initialiser
// ---------------------------------------------------------------------------
void config_set_defaults(RuntimeConfig *cfg) {
    if (!cfg) return;
    cfg->tx_periodic_enabled     = (TX_POLICY_PERIODIC_ENABLED != 0);
    cfg->tx_event_enabled        = (TX_POLICY_EVENT_ENABLED != 0);
    cfg->periodic_interval_s     = PERIODIC_WAKEUP_INTERVAL_S;
    cfg->min_event_interval_ms   = MIN_EVENT_INTERVAL_MS;
    cfg->wake_threshold_mg       = LIS2DW12_WAKE_THRESHOLD_MG;
    cfg->wake_duration_cycles    = LIS2DW12_WAKE_DURATION_CYCLES;
    cfg->alarm_tilt_x_deg        = 5.0f;   // ±5° default alarm threshold
    cfg->alarm_tilt_y_deg        = 5.0f;
    cfg->filter_alpha_static     = FILTER_ALPHA_STATIC;
    cfg->filter_alpha_dynamic    = FILTER_ALPHA_DYNAMIC;
    cfg->filter_motion_thresh_mg = FILTER_MOTION_THRESH_MG;
    cfg->temp_comp_ref_c         = TEMP_COMP_REF_CELSIUS;
    cfg->temp_comp_a             = TEMP_COMP_COEFF_A;
    cfg->temp_comp_b             = TEMP_COMP_COEFF_B;
    cfg->nvm_version             = NVM_CONFIG_VERSION;
    cfg->nvm_magic               = NVM_MAGIC_NUMBER;
}

// ---------------------------------------------------------------------------
ConfigSync::ConfigSync() : _cfg(nullptr) {}

// ---------------------------------------------------------------------------
void ConfigSync::begin(RuntimeConfig *cfg) {
    _cfg = cfg;
}

// ---------------------------------------------------------------------------
bool ConfigSync::syncFromNotehub(void) {
    if (!_cfg) return false;

    char buf[PAYLOAD_MAX_BYTES];
    bool found = false;

    NotecardStatus_t ret = notecard_recv_note(
        NOTECARD_INBOUND_NOTE, buf, sizeof(buf), found);

    if (ret != NOTECARD_OK || !found) return false;

    uint8_t applied = applyJson(buf);
    if (applied > 0) {
        // Validate and persist
        validateAndClamp(_cfg);
        nvm_save(reinterpret_cast<const uint8_t *>(_cfg), sizeof(RuntimeConfig));

#if FEATURE_SERIAL_DEBUG
        DEBUG_SERIAL.print(F("[CFG] Applied "));
        DEBUG_SERIAL.print(applied);
        DEBUG_SERIAL.println(F(" config keys from Notehub"));
#endif
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Minimal JSON key-value parser
// ---------------------------------------------------------------------------

// Helper: extract numeric value for a given key from flat JSON string.
// Returns true if key found; writes parsed value to *out.
static bool extract_float(const char *json, const char *key, float *out) {
    // Search for "key": and then parse the number
    char search[64];
    snprintf(search, sizeof(search), "\"%s\":", key);
    const char *p = strstr(json, search);
    if (!p) return false;
    p += strlen(search);
    // Skip whitespace
    while (*p == ' ' || *p == '\t') p++;
    char *end;
    *out = static_cast<float>(strtod(p, &end));
    return (end != p);
}

static bool extract_bool(const char *json, const char *key, bool *out) {
    char search[64];
    snprintf(search, sizeof(search), "\"%s\":", key);
    const char *p = strstr(json, search);
    if (!p) return false;
    p += strlen(search);
    while (*p == ' ' || *p == '\t') p++;
    if (strncmp(p, "true", 4) == 0)  { *out = true;  return true; }
    if (strncmp(p, "false", 5) == 0) { *out = false; return true; }
    return false;
}

static bool extract_uint32(const char *json, const char *key, uint32_t *out) {
    float v;
    if (!extract_float(json, key, &v)) return false;
    if (v < 0.0f || v > 4294967295.0f) return false;
    *out = static_cast<uint32_t>(v);
    return true;
}

static bool extract_uint16(const char *json, const char *key, uint16_t *out) {
    float v;
    if (!extract_float(json, key, &v)) return false;
    if (v < 0.0f || v > 65535.0f) return false;
    *out = static_cast<uint16_t>(v);
    return true;
}

// ---------------------------------------------------------------------------
uint8_t ConfigSync::applyJson(const char *json_str) {
    if (!_cfg || !json_str) return 0;

    uint8_t count = 0;
    bool    b;
    float   f;
    uint32_t u32;
    uint16_t u16;

    // Transmission policy
    if (extract_bool(json_str, "tx_periodic", &b))
        { _cfg->tx_periodic_enabled = b; count++; }
    if (extract_bool(json_str, "tx_event", &b))
        { _cfg->tx_event_enabled = b; count++; }
    if (extract_uint32(json_str, "periodic_interval_s", &u32))
        { _cfg->periodic_interval_s = u32; count++; }
    if (extract_uint32(json_str, "min_event_ms", &u32))
        { _cfg->min_event_interval_ms = u32; count++; }

    // Motion thresholds
    if (extract_uint16(json_str, "wake_thresh_mg", &u16))
        { _cfg->wake_threshold_mg = u16; count++; }

    // Tilt alarm
    if (extract_float(json_str, "alarm_x_deg", &f))
        { _cfg->alarm_tilt_x_deg = f; count++; }
    if (extract_float(json_str, "alarm_y_deg", &f))
        { _cfg->alarm_tilt_y_deg = f; count++; }

    // Filter
    if (extract_float(json_str, "alpha_static", &f))
        { _cfg->filter_alpha_static = f; count++; }
    if (extract_float(json_str, "alpha_dynamic", &f))
        { _cfg->filter_alpha_dynamic = f; count++; }
    if (extract_uint16(json_str, "motion_thresh_mg", &u16))
        { _cfg->filter_motion_thresh_mg = u16; count++; }

    // Temperature compensation
    if (extract_float(json_str, "tc_ref_c", &f))
        { _cfg->temp_comp_ref_c = f; count++; }
    if (extract_float(json_str, "tc_a", &f))
        { _cfg->temp_comp_a = f; count++; }
    if (extract_float(json_str, "tc_b", &f))
        { _cfg->temp_comp_b = f; count++; }

    return count;
}

// ---------------------------------------------------------------------------
const RuntimeConfig *ConfigSync::getConfig(void) const {
    return _cfg;
}

// ---------------------------------------------------------------------------
bool ConfigSync::validateAndClamp(RuntimeConfig *c) {
    // Periodic interval: minimum 60 s
    if (c->periodic_interval_s < 60) c->periodic_interval_s = 60;
    if (c->periodic_interval_s > 86400) c->periodic_interval_s = 86400;  // max 24h

    // Min event interval: 1 s – 1 h
    if (c->min_event_interval_ms < 1000)    c->min_event_interval_ms = 1000;
    if (c->min_event_interval_ms > 3600000) c->min_event_interval_ms = 3600000;

    // Wake threshold: 10 mg – 8000 mg
    if (c->wake_threshold_mg < 10)   c->wake_threshold_mg = 10;
    if (c->wake_threshold_mg > 8000) c->wake_threshold_mg = 8000;

    // Alarm thresholds: 0.1° – 45°
    c->alarm_tilt_x_deg = clampf(c->alarm_tilt_x_deg, 0.1f, 45.0f);
    c->alarm_tilt_y_deg = clampf(c->alarm_tilt_y_deg, 0.1f, 45.0f);

    // Filter alpha: 0.001 – 1.0
    c->filter_alpha_static  = clampf(c->filter_alpha_static,  0.001f, 1.0f);
    c->filter_alpha_dynamic = clampf(c->filter_alpha_dynamic, 0.001f, 1.0f);

    // Motion threshold: 5 mg – 4000 mg
    if (c->filter_motion_thresh_mg < 5)    c->filter_motion_thresh_mg = 5;
    if (c->filter_motion_thresh_mg > 4000) c->filter_motion_thresh_mg = 4000;

    return true;
}

// ---------------------------------------------------------------------------
float ConfigSync::clampf(float val, float lo, float hi) {
    if (val < lo) return lo;
    if (val > hi) return hi;
    return val;
}
