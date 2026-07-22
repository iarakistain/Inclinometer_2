# Configuration Schema — Remote OTA Config via Notehub

Configuration is delivered via a Notehub **inbound note** to the note file
`config.qi` (configurable via `NOTECARD_INBOUND_NOTE` in `config.h`).

The firmware fetches this note on each periodic wake-up cycle and applies
any recognised keys to the runtime configuration. Unknown keys are ignored.
Updated configuration is persisted to NVM (EEPROM emulation).

---

## How to Push a Config Update

1. Log into [Notehub.io](https://notehub.io)
2. Navigate to your project → Devices → select your device
3. Go to **Notes** → **Add Note**
4. Set file: `config.qi` (inbound — `.qi` suffix = inbound queue)
5. Paste the JSON body with the keys you want to update
6. Click **Add** — the note will be delivered on the next device sync

---

## Config Keys Reference

### Transmission Policy

| Key | Type | Default | Range | Description |
|-----|------|---------|-------|-------------|
| `tx_periodic` | bool | `true` | — | Enable/disable hourly status notes |
| `tx_event` | bool | `true` | — | Enable/disable vibration event notes |
| `periodic_interval_s` | uint32 | `3600` | 60–86400 | Seconds between periodic status reports |
| `min_event_ms` | uint32 | `5000` | 1000–3600000 | Min ms between successive event transmissions |

### Motion / Wake Detection

| Key | Type | Default | Range | Description |
|-----|------|---------|-------|-------------|
| `wake_thresh_mg` | uint16 | `250` | 10–8000 | LIS2DW12 wake threshold (milli-g) |
| `wake_dur_cycles` | uint8 | `2` | 1–3 | Number of ODR cycles above threshold before wake |

### Tilt Alarm Thresholds

| Key | Type | Default | Range | Description |
|-----|------|---------|-------|-------------|
| `alarm_x_deg` | float | `5.0` | 0.1–45.0 | X-axis tilt alarm threshold (degrees) |
| `alarm_y_deg` | float | `5.0` | 0.1–45.0 | Y-axis tilt alarm threshold (degrees) |

### Adaptive Filter

| Key | Type | Default | Range | Description |
|-----|------|---------|-------|-------------|
| `alpha_static` | float | `0.05` | 0.001–1.0 | EMA alpha in static (low-motion) state |
| `alpha_dynamic` | float | `0.30` | 0.001–1.0 | EMA alpha in dynamic (motion) state |
| `motion_thresh_mg` | uint16 | `50` | 5–4000 | Variance/motion threshold to switch filter state |

### Temperature Compensation

| Key | Type | Default | Range | Description |
|-----|------|---------|-------|-------------|
| `tc_ref_c` | float | `25.0` | −40–85 | Reference temperature (°C) for calibration |
| `tc_a` | float | `0.0` | any | Linear coefficient (°/°C) |
| `tc_b` | float | `0.0` | any | Quadratic coefficient (°/°C²) |

---

## Example: Tighten alarm threshold and increase sensitivity

```json
{
  "alarm_x_deg": 2.5,
  "alarm_y_deg": 2.5,
  "wake_thresh_mg": 150,
  "alpha_static": 0.03
}
```

## Example: Set temperature compensation coefficients

```json
{
  "tc_ref_c": 20.0,
  "tc_a": 0.0015,
  "tc_b": -0.00002
}
```

## Example: Extend reporting interval to save battery

```json
{
  "periodic_interval_s": 7200,
  "min_event_ms": 30000
}
```

---

## Validation and Error Handling

- Values outside the valid range are clamped to the nearest bound.
- Unrecognised keys are silently ignored.
- On successful application, the config is saved to NVM immediately.
- If the Notecard is not connected at boot, the previous NVM config is used.
- On first boot (no NVM config), compile-time defaults from `config.h` apply.

---

## NVM Layout

```
Offset 0:  [4 bytes] Magic = 0xA5A5A5A5
Offset 4:  [2 bytes] Data length
Offset 6:  [1 byte]  Config schema version
Offset 7:  [1 byte]  XOR checksum of data
Offset 8+: [N bytes] RuntimeConfig struct (raw)
```

If any field fails validation (magic mismatch, length mismatch, bad checksum,
wrong version), the firmware resets to compile-time defaults.
