/**
 * @file adaptive_filter.h
 * @brief Adaptive exponential moving average filter for tilt angle.
 *
 * The filter operates in one of two states:
 *   - STATIC:  Low alpha (FILTER_ALPHA_STATIC) — heavily smoothed output,
 *              suitable for low-noise environments when the structure is not
 *              moving.  Provides maximum noise rejection at the cost of slow
 *              tracking speed.
 *   - DYNAMIC: High alpha (FILTER_ALPHA_DYNAMIC) — faster tracking, higher
 *              noise bandwidth.  Activated when the LIS2DW12 or variance of
 *              recent IIS2ICLX samples exceeds FILTER_MOTION_THRESH_MG.
 *
 * Temperature compensation:
 *   A configurable polynomial correction is applied to the filtered angle:
 *     angle_corrected = angle_filtered + A × (T - T_ref) + B × (T - T_ref)²
 *
 * The compensation coefficients must be determined experimentally by placing
 * the sensor at a known reference angle and logging angle vs. temperature.
 * See docs/CALIBRATION.md for the calibration workflow.
 */

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "../config/config.h"

// ---------------------------------------------------------------------------
// Filter state enumeration
// ---------------------------------------------------------------------------

typedef enum {
    FILTER_STATE_INIT    = 0,  ///< Not yet initialised (collecting seed samples)
    FILTER_STATE_STATIC  = 1,  ///< Low-motion state — tight low-pass filter
    FILTER_STATE_DYNAMIC = 2,  ///< Motion detected — wider bandwidth
} FilterState_t;

// ---------------------------------------------------------------------------
// Filter result
// ---------------------------------------------------------------------------

/// Output from the adaptive filter for one measurement cycle
struct FilterResult {
    float         tilt_x_deg;       ///< Filtered tilt angle, X-axis (degrees)
    float         tilt_y_deg;       ///< Filtered tilt angle, Y-axis (degrees)
    float         tilt_x_comp_deg;  ///< Temperature-compensated X tilt (degrees)
    float         tilt_y_comp_deg;  ///< Temperature-compensated Y tilt (degrees)
    FilterState_t state;            ///< Current filter state
    float         alpha;            ///< Active EMA alpha coefficient
    bool          initialised;      ///< true after seed samples collected
};

// ---------------------------------------------------------------------------
// Adaptive filter class
// ---------------------------------------------------------------------------

/**
 * @brief Adaptive exponential moving average filter with temperature compensation.
 *
 * Usage:
 * @code
 *   AdaptiveFilter af;
 *   af.begin();
 *   // Each measurement cycle:
 *   FilterResult r = af.update(raw_tilt_x, raw_tilt_y, temperature_c, motion_mg);
 * @endcode
 */
class AdaptiveFilter {
public:
    AdaptiveFilter();

    /**
     * @brief Reset filter state to INIT and clear accumulators.
     */
    void begin(void);

    /**
     * @brief Update the filter with a new tilt sample.
     *
     * @param raw_tilt_x_deg  Unfiltered tilt angle on X-axis (degrees).
     * @param raw_tilt_y_deg  Unfiltered tilt angle on Y-axis (degrees).
     * @param temperature_c   Current temperature from SHT40 (°C).
     * @param motion_mg       RMS or peak acceleration from LIS2DW12 (milli-g),
     *                        used to decide filter state. Pass 0 if unknown.
     * @return                FilterResult with filtered + compensated angles.
     */
    FilterResult update(float raw_tilt_x_deg,
                        float raw_tilt_y_deg,
                        float temperature_c,
                        float motion_mg);

    /**
     * @brief Force filter state (e.g., after an acceleration event).
     * @param state  New state to apply immediately.
     */
    void forceState(FilterState_t state);

    /**
     * @brief Set temperature compensation coefficients at runtime.
     *
     * Coefficients can be loaded from NVM config.
     *
     * @param ref_c  Reference temperature (°C) at which calibration was done.
     * @param a      Linear coefficient (°/°C).
     * @param b      Quadratic coefficient (°/°C²).
     */
    void setTempCompCoeffs(float ref_c, float a, float b);

    /**
     * @brief Return the current filter state.
     */
    FilterState_t getState(void) const;

    /**
     * @brief Return number of samples processed since last begin() call.
     */
    uint32_t getSampleCount(void) const;

    /**
     * @brief Return the raw (pre-filter) variance of recent X-tilt samples.
     * @return Variance in (degrees)².
     */
    float getTiltVariance(void) const;

private:
    FilterState_t _state;
    float         _ema_x;       ///< Current EMA output for X-tilt
    float         _ema_y;       ///< Current EMA output for Y-tilt
    float         _alpha;       ///< Active alpha value

    // Temperature compensation parameters
    float _ref_temp_c;
    float _coeff_a;
    float _coeff_b;

    // Variance estimation (online Welford algorithm)
    uint32_t _n;           ///< Samples processed
    float    _mean_x;      ///< Running mean of X-tilt
    float    _m2_x;        ///< Running sum of squared deviations (Welford M2)

    uint8_t  _init_count;  ///< Samples collected during INIT phase

    float applyTempComp(float angle_deg, float temperature_c) const;
    void  updateVariance(float new_x);
    void  updateState(float motion_mg);
};
