# Calibration Guide — Tilt Sensor and Temperature Compensation

---

## 1. Overview

Two calibration procedures are documented here:

1. **Tilt offset calibration** — determine and correct the mechanical zero
   offset of the installed sensor (the IIS2ICLX gravity-vector angle when
   the structure is perfectly vertical/horizontal).

2. **Temperature compensation calibration** — determine the polynomial
   coefficients that correct tilt angle drift caused by temperature changes
   in the MEMS inclinometer.

---

## 2. Tools Required

- PC with serial terminal (115200 baud) connected to the device UART
- Precision inclinometer reference (e.g., digital level, ±0.01° accuracy)
- Temperature-controlled environment (−10 °C to +50 °C range) for temp cal
- Notehub account to push calibration coefficients via OTA config

---

## 3. Tilt Offset Calibration

### Objective
Determine the **zero-angle offset** of the installed sensor when the structure
is at its reference (level) position.

### Procedure

1. Mount the sensor permanently in its operational orientation.
2. Place the structure at the known reference position (e.g., truly horizontal
   or truly vertical, verified with a reference inclinometer).
3. Connect to the device via UART (115200 baud).
4. Let the device complete several periodic measurements.
5. Record the `tilt_x` and `tilt_y` values from the debug output or Notehub
   `status.qo` notes.
6. Average 5–10 consecutive readings to get a stable offset.
7. The offset values are the zero-reference errors to subtract from all future
   readings.

### Applying the Offset

The current firmware does **not** have a separate "offset" NVM field; the
temperature compensation intercept effectively absorbs the zero offset
when calibrated at the reference temperature.

**Option A (recommended):** After measuring the zero offset, set the
temperature compensation reference such that the `tc_a` coefficient includes
the offset correction. Push via `config.qi`:

```json
{
  "tc_ref_c": 25.0,
  "tc_a": -0.0015,
  "tc_b": 0.0
}
```

**Option B:** Add a `tilt_offset_x_deg` and `tilt_offset_y_deg` field to
`RuntimeConfig` and `CONFIG_SCHEMA.md`, and subtract in `AdaptiveFilter::applyTempComp()`.

---

## 4. Temperature Compensation Calibration

### Objective
Determine the polynomial coefficients `tc_a` (linear) and `tc_b` (quadratic)
for the model:

```
tilt_corrected = tilt_measured − tc_a × (T − T_ref) − tc_b × (T − T_ref)²
```

### Procedure

1. Mount the sensor at a **fixed, stable angle** (e.g., secured to a flat
   calibration jig at a known angle θ_ref, verified by a reference instrument).
2. Allow the sensor to stabilise at each temperature for at least 30 minutes.
3. Record `(temperature_c, tilt_xc)` pairs at multiple temperatures:

| Step | Temperature (°C) | Wait | Action |
|------|-----------------|------|--------|
| 1 | 25 (reference) | 30 min | Record baseline tilt |
| 2 | 0 | 30 min | Record tilt |
| 3 | −10 | 30 min | Record tilt |
| 4 | 40 | 30 min | Record tilt |
| 5 | 50 | 30 min | Record tilt |

4. For each data point, compute the apparent drift:
   `drift_i = tilt_i − tilt_reference`

5. Fit a polynomial to (T − T_ref, drift):
   `drift = a × ΔT + b × ΔT²`

6. Use a spreadsheet or Python to find `a` and `b`:

```python
import numpy as np
temps  = [0, -10, 40, 50]   # °C
drifts = [...]               # measured drifts in degrees
T_ref  = 25.0
dT     = [t - T_ref for t in temps]
# Fit 2nd-order polynomial: drift = a*dT + b*dT^2
coeffs = np.polyfit(dT, drifts, 2)
# coeffs[0] = b (quadratic), coeffs[1] = a (linear), coeffs[2] ≈ 0 (offset)
print(f"tc_a = {coeffs[1]:.6f}")
print(f"tc_b = {coeffs[0]:.8f}")
```

7. Push the coefficients via Notehub `config.qi`:

```json
{
  "tc_ref_c": 25.0,
  "tc_a": 0.001234,
  "tc_b": -0.0000056
}
```

### Typical Values

For most MEMS inclinometers, expect:
- `tc_a` in the range ±0.001 to ±0.01 °/°C
- `tc_b` in the range ±0.00001 to ±0.0001 °/°C²

Zero coefficients (default) disable compensation; this is acceptable if the
sensor operates in a narrow temperature range.

---

## 5. Verification

After applying calibration:

1. Monitor `tilt_xc` and `tilt_yc` (compensated values) vs `tilt_x` and `tilt_y`
   (raw filtered values) across the temperature range.
2. The compensated values should remain within ±0.05° of the reference angle
   across the calibration temperature range.
3. Repeat the calibration procedure seasonally (or when the sensor is moved
   to a different location) to verify coefficient validity.

---

## 6. Factory Reset

To reset the sensor to factory defaults (clear all calibration data from NVM):

Push a Notehub `config.qi` note with reset values:

```json
{
  "tc_ref_c": 25.0,
  "tc_a": 0.0,
  "tc_b": 0.0,
  "alarm_x_deg": 5.0,
  "alarm_y_deg": 5.0
}
```

Or call `nvm_erase()` from firmware (requires a code change or debug command).
