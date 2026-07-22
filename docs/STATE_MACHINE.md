# State Machine — SHM Tilt Sensor Node

The firmware is structured as a cooperative, event-driven state machine
managed by the `Scheduler` class (`src/system/scheduler.h`).

---

## States

| State | Enum value | Description |
|-------|-----------|-------------|
| `BOOT` | 0 | One-time initialisation (runs in `setup()`) |
| `SLEEP` | 1 | MCU in STOP2 low-power mode |
| `WAKE` | 2 | Wake interrupt received; determining source |
| `MEASURE` | 3 | Acquiring tilt, temperature, and battery data |
| `EVENT_CAPTURE` | 4 | Capturing vibration burst after accelerometer wake |
| `TRANSMIT` | 5 | Building and sending Notecard note |
| `CONFIG_SYNC` | 6 | Fetching OTA configuration from Notehub |
| `ERROR` | 7 | Unrecoverable error — watchdog will reset |

---

## State Transition Diagram

```
                          ┌──────────────────────────┐
                          │          BOOT            │
                          │  - hal_init()            │
                          │  - I2C init              │
                          │  - Sensor init           │
                          │  - NVM load config       │
                          │  - Notecard init         │
                          │  - Config sync           │
                          │  - Arm EXTI interrupt    │
                          │  - Filter init           │
                          │  - Arm RTC wakeup        │
                          └────────────┬─────────────┘
                                       │ boot complete
                                       ▼
                          ┌──────────────────────────┐◄─────────────────────────┐
                          │          SLEEP           │                          │
                          │  - prepareForSleep()     │                          │
                          │  - hal_sleep_until_wake()│                          │
                          │    (STOP2 mode)          │                          │
                          └────────────┬─────────────┘                          │
                                       │                                         │
              ┌────────────────────────┴──────────────────┐                     │
              │ RTC wake                                   │ ACCEL wake           │
              ▼                                            ▼                     │
 ┌────────────────────────┐               ┌──────────────────────────┐           │
 │         WAKE           │               │         WAKE             │           │
 │  (source = RTC)        │               │  (source = ACCEL)        │           │
 └────────────┬───────────┘               └────────────┬─────────────┘           │
              │                                        │                         │
              ▼                                        ▼                         │
 ┌────────────────────────┐               ┌──────────────────────────┐           │
 │        MEASURE         │               │     EVENT_CAPTURE        │           │
 │  - IIS2ICLX sample     │               │  - Read WAKE_UP_SRC reg  │           │
 │  - Adaptive filter     │               │  - Burst capture 8 samp  │           │
 │  - SHT40 sample        │               │  - IIS2ICLX tilt snap    │           │
 │  - Battery ADC         │               │  - Battery ADC           │           │
 │  - Evaluate alarm      │               │  - Classify severity     │           │
 └────────────┬───────────┘               └────────────┬─────────────┘           │
              │                                        │                         │
              │ TX_STATUS / TX_ALARM                   │ TX_EVENT / TX_ALARM     │
              ▼                                        ▼                         │
 ┌────────────────────────────────────────────────────────────────────┐           │
 │                          TRANSMIT                                  │           │
 │  - Build JSON payload (PayloadBuilder)                             │           │
 │  - notecard_send_note()                                            │           │
 │  - Retry up to TX_POLICY_RETRY_COUNT times on failure              │           │
 │  - TxPolicy::notifyTxComplete()                                    │           │
 └────────────────────────────────────────────────────────────────────┘           │
              │                                                                   │
              ▼                                                                   │
 ┌────────────────────────┐                                                       │
 │      CONFIG_SYNC       │                                                       │
 │  - notecard_recv_note  │                                                       │
 │    ("config.qi")       │                                                       │
 │  - ConfigSync::applyJson│                                                      │
 │  - nvm_save() if changed│                                                      │
 └────────────┬───────────┘                                                       │
              │                                                                   │
              └───────────────────────────────────────────────────────────────────┘
```

---

## Entry/Exit Conditions

### SLEEP Entry
- All sensors powered down (IIS2ICLX: ODR=0, SHT40: auto-idle)
- Wire (I2C) bus disabled
- Debug UART disabled (if FEATURE_SERIAL_DEBUG)
- Optional sensor power rail switched off
- RTC wakeup timer armed
- LIS2DW12 EXTI interrupt armed (stays active during sleep)

### SLEEP Exit (Wake)
- Sensor power rail re-enabled (if applicable)
- Wire (I2C) re-initialised at 400 kHz
- Debug UART re-initialised
- IIS2ICLX powered up, warmup delay applied
- Watchdog fed

### MEASURE vs EVENT_CAPTURE selection
- If `s_accel_fired` flag is set or `WAKE_SOURCE_ACCEL` bit is set → EVENT_CAPTURE
- Otherwise → MEASURE (covers RTC wake, GPIO wake, or unknown wake)

### TRANSMIT conditions
- `TxPolicy::evaluate()` returns a non-`TX_NONE` decision
- Battery not critical (if critical: only `TX_LOW_BATT` once, then silence)
- Event TX rate-limited by `min_event_ms`

---

## Error Handling

- Sensor `begin()` failure: logged via `diag_log_error()`, transition to `STATE_ERROR`
- `STATE_ERROR`: blinks LED 10× at 200 ms intervals, then stops feeding watchdog
- Watchdog resets MCU, which restarts from `BOOT`
- On reset: `diag_init()` detects `RESET_CAUSE_WATCHDOG` and logs it
- Non-fatal errors (Notecard TX failure): logged, retried, then skipped;
  device continues to `CONFIG_SYNC` and then `SLEEP`

---

## Watchdog Integration

The IWDG is fed (`hal_watchdog_feed()`) at these points:
- Start of each `run()` call
- After each sensor read
- During any `hal_delay_ms()` call (inside the delay loop)
- After Notecard TX (which can take up to 30 s)
- Before entering `hal_sleep_until_wake()`

The watchdog is intentionally **not** fed in `STATE_ERROR` to trigger a reset
after the LED blink sequence.
