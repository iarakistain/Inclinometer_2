# SHM Tilt Sensor Node — Firmware v1.0.0

**MCU:** STM32L432KC · **Framework:** Arduino (STM32duino)  
**Status:** Initial release — production-quality codebase

---

## Changelog

### v1.0.0 — Initial Implementation
- Full firmware scaffold for STM32L432 battery-powered SHM tilt node
- IIS2ICLX dual-axis inclinometer driver with averaged angle computation
- LIS2DW12 accelerometer driver with interrupt wake-up and burst capture
- SHT40 temperature/humidity sensor driver with CRC validation
- Blues Wireless Notecard I2C transport (note-c library integration)
- Adaptive EMA filter with static/dynamic state and Welford variance tracking
- Temperature compensation with configurable polynomial coefficients
- Battery ADC monitoring with linear SoC model
- Event-driven TX policy: periodic + vibration-triggered + alarm + low-battery
- NVM configuration persistence via EEPROM emulation
- Notehub OTA configuration sync (inbound "config.qi" note)
- STOP2 low-power sleep with RTC and EXTI wake sources
- Independent Watchdog (IWDG) integration
- State machine: BOOT → SLEEP → WAKE → MEASURE/EVENT → TRANSMIT → SLEEP
- Full documentation suite (power budget, config schema, telemetry, calibration, state machine)

---

## Architecture Overview

```
┌─────────────────────────────────────────────────────────┐
│  STM32L432KC                                            │
│                                                         │
│  ┌─────────┐  ┌──────────┐  ┌────────┐  ┌──────────┐   │
│  │IIS2ICLX │  │ LIS2DW12 │  │ SHT40  │  │Notecard  │   │
│  │Inclin.  │  │ Accel.   │  │ T+RH   │  │(Blues)   │   │
│  └────┬────┘  └────┬─────┘  └───┬────┘  └────┬─────┘   │
│       │            │            │             │         │
│       └────────────┴────────────┘             │         │
│                    │ I2C (Wire)                │ I2C     │
│  ┌─────────────────┴───────────────────────────┴──────┐  │
│  │                    HAL / Arduino Core              │  │
│  └────────────────────────────────────────────────────┘  │
│                                                         │
│  ┌────────────┐  ┌──────────────┐  ┌─────────────────┐  │
│  │  Scheduler │  │ AdaptiveFilter│  │ PayloadBuilder  │  │
│  │ (State     │  │ (EMA + temp  │  │ (JSON status/   │  │
│  │  Machine)  │  │  compensation│  │  event notes)   │  │
│  └────────────┘  └──────────────┘  └─────────────────┘  │
│                                                         │
│  ┌────────────┐  ┌──────────────┐  ┌─────────────────┐  │
│  │  TxPolicy  │  │  ConfigSync  │  │  NvmConfig      │  │
│  │ (rate limit│  │ (OTA config  │  │ (EEPROM persist)│  │
│  │  backoff)  │  │  from Notehub│  │                 │  │
│  └────────────┘  └──────────────┘  └─────────────────┘  │
│                                                         │
│  Power: STOP2 sleep, RTC wake (1h), EXTI wake (ACCEL)  │
└─────────────────────────────────────────────────────────┘
```

### Module Map

| Directory | Module | Responsibility |
|-----------|--------|----------------|
| `src/config/` | `config.h`, `pins.h` | Compile-time constants and pin assignments |
| `src/hal/` | `hal_stm32.h/cpp` | Clock, RTC, STOP2, IWDG, EXTI abstractions |
| `src/sensors/` | `iis2iclx`, `lis2dw12`, `sht40` | Sensor drivers |
| `src/power/` | `power_manager` | Battery ADC, coordinated sleep/wake |
| `src/filter/` | `adaptive_filter` | EMA + temperature compensation |
| `src/telemetry/` | `payload_builder`, `tx_policy` | JSON payloads, TX rate control |
| `src/notecard/` | `notecard_transport`, `config_sync` | Notecard I2C, OTA config |
| `src/storage/` | `nvm_config` | EEPROM emulation for config persistence |
| `src/system/` | `scheduler`, `diagnostics` | State machine, error logging, WDG |
| `src/main.cpp` | Entry point | `setup()` / `loop()` |

---

## Dependencies / Libraries

| Library | Version | Source |
|---------|---------|--------|
| STM32duino Arduino Core | ≥ 2.7.0 | https://github.com/stm32duino/Arduino_Core_STM32 |
| STM32LowPower | ≥ 2.0.0 | https://github.com/stm32duino/STM32LowPower |
| STM32RTC | ≥ 1.4.0 | https://github.com/stm32duino/STM32RTC |
| Blues Wireless Notecard | ≥ 1.5.0 | https://github.com/blues/note-arduino |
| Arduino EEPROM | Built-in | STM32duino core (emulated) |

> **Note:** The `IWatchdog` library is part of the STM32duino core extras. If your
> core version does not include it, the HAL falls back to direct IWDG register access.

---

## Pin Mapping (Placeholders)

Update `src/config/pins.h` with your actual PCB connections.

| Signal | MCU Pin | Default | Notes |
|--------|---------|---------|-------|
| I2C SDA | PB7 | `SDA` | Shared bus for all sensors + Notecard |
| I2C SCL | PB6 | `SCL` | Shared bus for all sensors + Notecard |
| LIS2DW12 INT1 | PB3 | D13 | Motion wake interrupt (EXTI) |
| LIS2DW12 INT2 | — | -1 | Optional; set to -1 if unused |
| IIS2ICLX INT1 | — | -1 | Optional data-ready; set to -1 for polled mode |
| Battery ADC | PA0 | A0 | Battery voltage divider output |
| Sensor PWR EN | — | -1 | Optional power rail switch (active-high) |
| Notecard ATTN | — | -1 | Optional inbound note interrupt |
| Status LED | Built-in | `LED_BUILTIN` | Debug indicator |
| UART TX (NC) | PA9 | D1 | Only used when `FEATURE_NOTECARD_I2C=0` |
| UART RX (NC) | PA10 | D0 | Only used when `FEATURE_NOTECARD_I2C=0` |

---

## Build & Flash Instructions

### PlatformIO (recommended)

```bash
# Install PlatformIO CLI
pip install platformio

# Build (debug)
pio run -e nucleo_l432kc

# Build (release — debug output disabled)
pio run -e nucleo_l432kc_release

# Flash via ST-Link
pio run -e nucleo_l432kc --target upload

# Serial monitor
pio device monitor --baud 115200
```

### Arduino IDE

1. Install **Arduino Core for STM32** board package via Boards Manager:
   - URL: `https://github.com/stm32duino/BoardManagerFiles/raw/main/package_stmicroelectronics_index.json`
2. Select board: **Nucleo-32 > Nucleo L432KC**
3. Install libraries via Library Manager:
   - "Blues Wireless Notecard"
   - "STM32LowPower"
   - "STM32RTC"
4. Open `src/main.cpp` (or copy all `src/` files into a `.ino` folder)
5. Compile and upload via the ST-Link programmer

---

## Power Optimization Guidance

Target sleep current: **< 10 µA** total system.

See [`docs/POWER_BUDGET.md`](docs/POWER_BUDGET.md) for the full power budget
breakdown and the path to achieving < 10 µA.

### Quick checklist

- [x] **MCU in STOP2** — ~1.6 µA core (MSI clock off, SRAM retained)
- [x] **LSE for RTC** — ~0.9 µA (32.768 kHz crystal)
- [x] **IIS2ICLX powered down** between measurement cycles
- [x] **SHT40 idle** — ~0.4 µA standby (no explicit shutdown needed)
- [x] **LIS2DW12 at 12.5 Hz LP** — ~14 µA during wake detection (required for interrupt)
- [x] **I2C bus disabled** before sleep (eliminates pull-up leakage)
- [x] **Debug UART disabled** before sleep
- [x] **Unused GPIO → ANALOG** mode (no floating-input leakage)
- [ ] **Sensor power rail switch** — install P-FET or load switch on `PIN_SENSOR_PWR_EN` to also cut LIS2DW12 between events
- [ ] **Notecard low-power mode** — `card.sleep` issued; relies on Notecard's own sleep management
- [ ] **Battery divider switch** — use a GPIO-switched resistor divider so ADC measurement does not draw current during sleep

### Compile-time power knobs

| Flag | Effect on power |
|------|----------------|
| `#undef FEATURE_SERIAL_DEBUG` | Eliminates UART peripheral leakage |
| `#define PERIODIC_WAKEUP_INTERVAL_S 7200` | 2× less frequent wakes |
| `#define IIS2ICLX_SAMPLES 16` | Half the IIS2ICLX active time |
| `PIN_SENSOR_PWR_EN` set to valid pin | Enables power-rail gating |

---

## Remote Configuration (OTA)

Push a Notehub inbound note to `config.qi` on your device with any subset of:

```json
{
  "tx_periodic": true,
  "tx_event": true,
  "periodic_interval_s": 3600,
  "alarm_x_deg": 5.0,
  "alarm_y_deg": 5.0,
  "wake_thresh_mg": 250,
  "alpha_static": 0.05,
  "alpha_dynamic": 0.30
}
```

See [`docs/CONFIG_SCHEMA.md`](docs/CONFIG_SCHEMA.md) for all available keys.

---

## Notehub Product UID

Before deploying, update `NOTECARD_PRODUCT_UID` in `src/config/config.h`:

```c
#define NOTECARD_PRODUCT_UID   "com.your-company.your-project"
```

---

## License

MIT License. See LICENSE file for details.