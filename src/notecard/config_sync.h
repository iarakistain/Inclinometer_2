/**
 * @file config_sync.h
 * @brief OTA configuration synchronisation via Notehub inbound notes.
 *
 * Firmware configuration can be updated remotely via Notehub by creating
 * an inbound note in the note file defined by NOTECARD_INBOUND_NOTE
 * ("config.qi" by default).  This module:
 *
 *   1. Fetches the inbound configuration note (if present).
 *   2. Parses recognised keys and applies valid values to the runtime config.
 *   3. Persists the updated config to NVM for survival across power cycles.
 *
 * Configuration keys and their defaults are documented in docs/CONFIG_SCHEMA.md.
 *
 * Unrecognised keys are silently ignored; invalid values are replaced with
 * the compile-time default.  This ensures a malformed or partial note does
 * not break the firmware.
 */

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "../config/config.h"
#include "../storage/nvm_config.h"

// ---------------------------------------------------------------------------
// Runtime configuration structure
// ---------------------------------------------------------------------------

/**
 * @brief All runtime-adjustable configuration parameters.
 *
 * Loaded from NVM on boot; can be updated via Notehub inbound note.
 * Compile-time constants in config.h define the initial/default values.
 */
struct RuntimeConfig {
    // Transmission policy
    bool     tx_periodic_enabled;     ///< Enable hourly status note
    bool     tx_event_enabled;        ///< Enable vibration event note
    uint32_t periodic_interval_s;     ///< Seconds between periodic reports
    uint32_t min_event_interval_ms;   ///< Min ms between event transmissions

    // Motion detection
    uint16_t wake_threshold_mg;       ///< LIS2DW12 wake threshold (milli-g)
    uint8_t  wake_duration_cycles;    ///< LIS2DW12 wake duration cycles

    // Tilt alarm thresholds
    float    alarm_tilt_x_deg;        ///< Alarm if |tilt_x| > this (degrees)
    float    alarm_tilt_y_deg;        ///< Alarm if |tilt_y| > this (degrees)

    // Filter parameters
    float    filter_alpha_static;     ///< EMA alpha in static state
    float    filter_alpha_dynamic;    ///< EMA alpha in dynamic state
    uint16_t filter_motion_thresh_mg; ///< Threshold to switch filter state

    // Temperature compensation
    float    temp_comp_ref_c;         ///< Reference temperature (°C)
    float    temp_comp_a;             ///< Linear coefficient
    float    temp_comp_b;             ///< Quadratic coefficient

    // NVM housekeeping
    uint32_t nvm_version;             ///< Schema version (NVM_CONFIG_VERSION)
    uint32_t nvm_magic;               ///< Magic number (NVM_MAGIC_NUMBER)
};

// ---------------------------------------------------------------------------
// Default initialiser
// ---------------------------------------------------------------------------

/**
 * @brief Fill a RuntimeConfig with compile-time defaults.
 * @param cfg  Pointer to config to initialise.
 */
void config_set_defaults(RuntimeConfig *cfg);

// ---------------------------------------------------------------------------
// Config sync class
// ---------------------------------------------------------------------------

/**
 * @brief Synchronises runtime config from Notehub inbound notes.
 *
 * Usage:
 * @code
 *   RuntimeConfig cfg;
 *   ConfigSync cs;
 *   cs.begin(&cfg);
 *   cs.syncFromNotehub();  // Call during periodic wake cycle
 * @endcode
 */
class ConfigSync {
public:
    ConfigSync();

    /**
     * @brief Attach the runtime config structure to manage.
     * @param cfg  Pointer to RuntimeConfig; must remain valid for lifetime of object.
     */
    void begin(RuntimeConfig *cfg);

    /**
     * @brief Attempt to fetch and apply a config note from Notehub.
     *
     * @return true if a config note was received and applied.
     */
    bool syncFromNotehub(void);

    /**
     * @brief Apply a JSON string (already fetched) to the runtime config.
     *
     * Used internally and exposed for unit testing.
     *
     * @param json_str  Null-terminated JSON object string.
     * @return          Number of keys successfully applied.
     */
    uint8_t applyJson(const char *json_str);

    /**
     * @brief Return a pointer to the managed RuntimeConfig.
     */
    const RuntimeConfig *getConfig(void) const;

private:
    RuntimeConfig *_cfg;

    bool  validateAndClamp(RuntimeConfig *tmp);
    float clampf(float val, float lo, float hi);
};
