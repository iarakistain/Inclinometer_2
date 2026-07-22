# Power Budget — SHM Tilt Sensor Node

Target: **< 10 µA total system sleep current**

---

## Assumptions

| Assumption | Value | Source |
|------------|-------|--------|
| Supply voltage | 3.3 V | Li-ion through LDO |
| Temperature | 25 °C | Datasheet worst-case at 25 °C (current increases ~15 % at 85 °C) |
| MCU core clock during sleep | None (STOP2 — only LSE active) | STM32L4 RM |
| External oscillator | 32.768 kHz LSE crystal | Required for RTC |
| I2C pull-ups | 4.7 kΩ to 3.3V (typical) | PCB design |
| LIS2DW12 mode | Low-power mode 1, 12.5 Hz ODR | Required for interrupt wake |
| Notecard sleep mode | card.sleep issued before MCU sleep | Notecard datasheet |
| Battery divider resistors | 100 kΩ / 100 kΩ | Configurable in config.h |

---

## Sleep Current Budget

| Component | Sleep current | Notes |
|-----------|--------------|-------|
| STM32L432 core (STOP2) | 1.6 µA | DS, VDD=3.3V, SRAM retained, RTC on |
| LSE crystal oscillator | 0.9 µA | Typical at 3.3 V |
| IIS2ICLX inclinometer | 3.0 µA | Power-down mode (ODR=0) |
| SHT40 temperature sensor | 0.4 µA | Idle (between measurements) |
| LIS2DW12 accelerometer | 14.0 µA | LP mode 1 @ 12.5 Hz (required for wake) |
| Blues Notecard (sleep) | < 8 µA | card.sleep mode, measured by Blues |
| I2C pull-ups (disabled) | ~0 µA | Wire.end() called; no bus activity |
| Battery divider | 16.5 µA | 3300 mV / (100k+100k) = 16.5 µA **continuously** |
| **Subtotal (no divider switch)** | **~44 µA** | — |
| **Subtotal (with divider switch)** | **~28 µA** | Divider disconnected during sleep |
| **LIS2DW12 power gated** | **~14 µA** | If sensor rail is switched off |

### Current summary without hardware switches

```
MCU STOP2:        1.6 µA
LSE:              0.9 µA
IIS2ICLX PD:      3.0 µA
SHT40 idle:       0.4 µA
LIS2DW12 LP1:    14.0 µA  ← dominant
Notecard sleep:   8.0 µA  ← second dominant
Pull-ups (off):   0.0 µA
Batt divider:    16.5 µA  ← third dominant (must be switched)
─────────────────────────
Total:           ~44.4 µA
```

---

## Path to < 10 µA

The < 10 µA target **requires** hardware changes beyond the firmware:

### Step 1: Switch battery measurement divider (−16.5 µA)

Add a P-FET or GPIO-switched series resistor so the divider only draws
current during the ADC reading window (~1 ms per wake cycle).

**Impact:** −16.5 µA → total ~28 µA

### Step 2: Use Notecard ATTN wake + extended sleep (−8 µA average)

Configure `hub.set mode=periodic` with a 1-hour sync interval. The Notecard
enters its own deep sleep between syncs. Measured sleep current from Blues:
< 3 µA in LPS (Low-Power Standby) mode available on newer Notecard firmware.

**Impact:** −5 µA → total ~23 µA

### Step 3: LIS2DW12 on a switchable power rail (−14 µA)

This is the highest-impact hardware change. Install a P-channel FET
(e.g., DMG2305UX) on the LIS2DW12 VDD line controlled by `PIN_SENSOR_PWR_EN`.

- During STOP2 sleep: cut power to LIS2DW12 (0 µA)
- Reconfigure wake using RTC alarm only, or use an alternative always-on
  wake mechanism (e.g., STM32 LPTIM-triggered GPIO)

**Impact:** −14 µA → total ~9 µA (**target achieved**)

### Summary table

| Step | Action | Current saved | Cumulative |
|------|--------|---------------|-----------|
| Baseline | As-implemented | 0 | 44 µA |
| 1 | Switch battery divider | −16.5 µA | ~28 µA |
| 2 | Notecard LPS mode | −5 µA | ~23 µA |
| 3 | LIS2DW12 power gate | −14 µA | **~9 µA** |

---

## Active Current (during measurement cycle)

| Phase | Duration | Current | Energy |
|-------|----------|---------|--------|
| MCU active + I2C init | 50 ms | 4 mA | 200 µJ |
| IIS2ICLX measurement (32 samples @ 12 Hz) | ~2.7 s | 0.3 mA | 2.7 mJ |
| SHT40 measurement | 12 ms | 1.5 mA | 27 µJ |
| Battery ADC | 5 ms | 4 mA | 20 µJ |
| Notecard TX + sync | 5–30 s | 30–60 mA | 900 mJ |

Active cycle total (hourly): ~900 mJ + overhead ≈ 1 J per hour

**Battery life estimate (2000 mAh Li-ion @ 3.7V = 26.6 kJ):**
- Sleep only: 26.6 kJ / (9 µA × 3.7V) ≈ **11 years**
- With hourly active cycle: 26.6 kJ / (9µA×3.7V + 1J/3600s) ≈ **~2.5 years**

> Actual battery life depends on Notecard TX duration, signal strength,
> temperature, and battery aging. The above is a first-order estimate.

---

## Compile-Time Power Flags

```c
// In src/config/config.h — adjust for production:

// Disable debug UART (saves ~0.5 µA leakage from UART peripheral)
#undef FEATURE_SERIAL_DEBUG

// Reduce IIS2ICLX samples to shorten active window
#define IIS2ICLX_SAMPLES 16   // vs default 32

// Use 2-hour wake interval to halve TX energy
#define PERIODIC_WAKEUP_INTERVAL_S  7200
```
