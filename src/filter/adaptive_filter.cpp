/**
 * @file adaptive_filter.cpp
 * @brief Adaptive EMA filter implementation with Welford variance tracking.
 *
 * State transition logic:
 *   INIT   → STATIC  after FILTER_INIT_SAMPLES seed samples (alpha forced to
 *                    FILTER_ALPHA_STATIC to fill the EMA register).
 *   STATIC → DYNAMIC when motion_mg > FILTER_MOTION_THRESH_MG OR tilt
 *                    variance > (FILTER_MOTION_THRESH_MG/1000)² g²
 *   DYNAMIC→ STATIC  when motion_mg < FILTER_MOTION_THRESH_MG/2 (hysteresis)
 *                    AND variance is below threshold.
 */

#include "adaptive_filter.h"
#include <math.h>
#include <string.h>

// ---------------------------------------------------------------------------
AdaptiveFilter::AdaptiveFilter()
    : _state(FILTER_STATE_INIT)
    , _ema_x(0.0f)
    , _ema_y(0.0f)
    , _alpha(FILTER_ALPHA_STATIC)
    , _ref_temp_c(TEMP_COMP_REF_CELSIUS)
    , _coeff_a(TEMP_COMP_COEFF_A)
    , _coeff_b(TEMP_COMP_COEFF_B)
    , _n(0)
    , _mean_x(0.0f)
    , _m2_x(0.0f)
    , _init_count(0)
{}

// ---------------------------------------------------------------------------
void AdaptiveFilter::begin(void) {
    _state      = FILTER_STATE_INIT;
    _ema_x      = 0.0f;
    _ema_y      = 0.0f;
    _alpha      = FILTER_ALPHA_STATIC;
    _n          = 0;
    _mean_x     = 0.0f;
    _m2_x       = 0.0f;
    _init_count = 0;
}

// ---------------------------------------------------------------------------
FilterResult AdaptiveFilter::update(float raw_x, float raw_y,
                                    float temperature_c, float motion_mg) {
    FilterResult res = {};

    if (_state == FILTER_STATE_INIT) {
        // During init: force-feed EMA with raw samples at high alpha
        if (_init_count == 0) {
            _ema_x = raw_x;
            _ema_y = raw_y;
        } else {
            // Use alpha = 1/(init_count+1) for running average initialisation
            float a_init = 1.0f / static_cast<float>(_init_count + 1);
            _ema_x = _ema_x + a_init * (raw_x - _ema_x);
            _ema_y = _ema_y + a_init * (raw_y - _ema_y);
        }
        _init_count++;

        if (_init_count >= FILTER_INIT_SAMPLES) {
            _state = FILTER_STATE_STATIC;
            _alpha = FILTER_ALPHA_STATIC;
        }
    } else {
        // Determine state based on motion signal
        updateState(motion_mg);

        // Apply EMA
        _ema_x = _ema_x + _alpha * (raw_x - _ema_x);
        _ema_y = _ema_y + _alpha * (raw_y - _ema_y);
    }

    // Update variance tracker (X-axis)
    updateVariance(raw_x);

    // Build result
    res.tilt_x_deg      = _ema_x;
    res.tilt_y_deg      = _ema_y;
    res.state           = _state;
    res.alpha           = _alpha;
    res.initialised     = (_state != FILTER_STATE_INIT);

#if FEATURE_TEMPERATURE_COMPENSATION
    res.tilt_x_comp_deg = applyTempComp(_ema_x, temperature_c);
    res.tilt_y_comp_deg = applyTempComp(_ema_y, temperature_c);
#else
    res.tilt_x_comp_deg = _ema_x;
    res.tilt_y_comp_deg = _ema_y;
    (void)temperature_c;
#endif

    return res;
}

// ---------------------------------------------------------------------------
void AdaptiveFilter::forceState(FilterState_t state) {
    _state = state;
    _alpha = (state == FILTER_STATE_DYNAMIC) ? FILTER_ALPHA_DYNAMIC
                                              : FILTER_ALPHA_STATIC;
}

// ---------------------------------------------------------------------------
void AdaptiveFilter::setTempCompCoeffs(float ref_c, float a, float b) {
    _ref_temp_c = ref_c;
    _coeff_a    = a;
    _coeff_b    = b;
}

// ---------------------------------------------------------------------------
FilterState_t AdaptiveFilter::getState(void) const {
    return _state;
}

// ---------------------------------------------------------------------------
uint32_t AdaptiveFilter::getSampleCount(void) const {
    return _n;
}

// ---------------------------------------------------------------------------
float AdaptiveFilter::getTiltVariance(void) const {
    if (_n < 2) return 0.0f;
    return _m2_x / static_cast<float>(_n - 1);
}

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------
float AdaptiveFilter::applyTempComp(float angle_deg, float temp_c) const {
    float dt   = temp_c - _ref_temp_c;
    float corr = _coeff_a * dt + _coeff_b * dt * dt;
    return angle_deg - corr;
}

void AdaptiveFilter::updateVariance(float new_x) {
    _n++;
    float delta  = new_x - _mean_x;
    _mean_x     += delta / static_cast<float>(_n);
    float delta2 = new_x - _mean_x;
    _m2_x       += delta * delta2;
}

void AdaptiveFilter::updateState(float motion_mg) {
    // Convert variance to mg for comparison
    float var_mg = sqrtf(getTiltVariance()) * 1000.0f;  // rough approximation
    float combined_motion = (motion_mg > var_mg) ? motion_mg : var_mg;

    constexpr float threshold     = static_cast<float>(FILTER_MOTION_THRESH_MG);
    constexpr float threshold_low = threshold * 0.5f;  // Hysteresis

    if (_state == FILTER_STATE_STATIC) {
        if (combined_motion > threshold) {
            _state = FILTER_STATE_DYNAMIC;
            _alpha = FILTER_ALPHA_DYNAMIC;
        }
    } else if (_state == FILTER_STATE_DYNAMIC) {
        if (combined_motion < threshold_low) {
            _state = FILTER_STATE_STATIC;
            _alpha = FILTER_ALPHA_STATIC;
        }
    }
}
