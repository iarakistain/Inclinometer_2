# Telemetry Schema — Notecard Note Payloads

The firmware sends two types of notes to Notehub:

| Note file | Trigger | Description |
|-----------|---------|-------------|
| `status.qo` | Periodic (RTC, hourly) | Full sensor snapshot |
| `event.qo` | Vibration wake / tilt alarm | Vibration event details |

Both payloads are JSON objects sent as the `body` of a `note.add` request.

---

## Status Note (`status.qo`)

Sent every `periodic_interval_s` seconds (default: 3600 s / 1 hour).

### Fields

| Field | Type | Unit | Description |
|-------|------|------|-------------|
| `fw` | string | — | Firmware version (e.g. `"1.0.0"`) |
| `uid` | string | — | Device unique ID (24 hex chars) |
| `tilt_x` | float | ° | Filtered X-axis tilt angle |
| `tilt_y` | float | ° | Filtered Y-axis tilt angle |
| `tilt_xc` | float | ° | Temperature-compensated X tilt |
| `tilt_yc` | float | ° | Temperature-compensated Y tilt |
| `temp` | float | °C | Ambient temperature (SHT40) |
| `hum` | float | % RH | Relative humidity (SHT40) |
| `batt_mv` | float | mV | Battery voltage |
| `batt_pct` | uint | % | Battery state of charge |
| `filt_state` | uint | — | Filter state: 0=INIT, 1=STATIC, 2=DYNAMIC |
| `filt_alpha` | float | — | Active EMA alpha coefficient |
| `alarm_x` | bool | — | X-axis tilt alarm active |
| `alarm_y` | bool | — | Y-axis tilt alarm active |
| `uptime` | uint32 | s | MCU uptime since last boot |

### Example

```json
{
  "fw": "1.0.0",
  "uid": "4E00210011503733",
  "tilt_x": 1.234,
  "tilt_y": -0.512,
  "tilt_xc": 1.228,
  "tilt_yc": -0.508,
  "temp": 23.4,
  "hum": 58.1,
  "batt_mv": 3820,
  "batt_pct": 74,
  "filt_state": 1,
  "filt_alpha": 0.050,
  "alarm_x": false,
  "alarm_y": false,
  "uptime": 7203
}
```

---

## Event Note (`event.qo`)

Sent immediately when LIS2DW12 detects motion exceeding the wake threshold,
or when the tilt angle exceeds the alarm threshold.

Rate-limited by `min_event_ms` (default: 5000 ms) to prevent flooding.

### Fields

| Field | Type | Unit | Description |
|-------|------|------|-------------|
| `fw` | string | — | Firmware version |
| `uid` | string | — | Device unique ID |
| `type` | string | — | Always `"vibration"` |
| `severity` | string | — | `"info"`, `"low"`, `"medium"`, `"high"`, `"alarm"` |
| `sev_code` | uint | — | Severity as integer (0–4) |
| `wake_x` | bool | — | Motion detected on X axis |
| `wake_y` | bool | — | Motion detected on Y axis |
| `wake_z` | bool | — | Motion detected on Z axis |
| `ff` | bool | — | Free-fall detected |
| `peak_g` | float | g | Peak acceleration magnitude at wake |
| `tilt_x` | float | ° | X tilt at time of event (temperature compensated) |
| `tilt_y` | float | ° | Y tilt at time of event (temperature compensated) |
| `batt_mv` | float | mV | Battery voltage |
| `batt_pct` | uint | % | Battery state of charge |
| `raw_src` | uint | — | Raw `WAKE_UP_SRC` register (LIS2DW12) for diagnostics |

### Severity Classification

| Severity | Condition |
|----------|-----------|
| `info` | Wake threshold crossed (lowest intensity) |
| `low` | Peak > wake threshold |
| `medium` | Peak > 2× wake threshold |
| `high` | Peak > 4× wake threshold |
| `alarm` | Tilt angle exceeds `alarm_x_deg` or `alarm_y_deg` |

### Example

```json
{
  "fw": "1.0.0",
  "uid": "4E00210011503733",
  "type": "vibration",
  "severity": "medium",
  "sev_code": 2,
  "wake_x": true,
  "wake_y": false,
  "wake_z": true,
  "ff": false,
  "peak_g": 0.612,
  "tilt_x": 1.265,
  "tilt_y": -0.490,
  "batt_mv": 3810,
  "batt_pct": 73,
  "raw_src": 5
}
```

---

## Low-Battery Alert

When battery SoC drops below ~3% (critical), a **status note** is sent with
`batt_pct` close to 0 and the transmission policy suppresses all further notes.

---

## Notehub Routing

Recommended Notehub routing rules:

- Route `status.qo` → your time-series database / dashboard
- Route `event.qo` → alerting system (email, SMS, PagerDuty, webhook)
- Route any note with `alarm_x: true` or `alarm_y: true` → high-priority alert

---

## Units Summary

| Measurement | Unit | Range |
|-------------|------|-------|
| Tilt angle | degrees (°) | −90 to +90 |
| Temperature | °C | −40 to +85 |
| Humidity | % RH | 0 to 100 |
| Battery voltage | mV | 0 to 4200 |
| Battery SoC | % | 0 to 100 |
| Acceleration | g | 0 to ±4 g (LIS2DW12 FS setting) |
| Uptime | seconds | 0 to ~136 years |
