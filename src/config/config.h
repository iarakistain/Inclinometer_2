/**
 * @file config.h
 * @brief Compile-time configuration for the SHM Tilt Sensor Node
 *
 * This header contains all compile-time configurable parameters. Override
 * any of these via a platformio.ini build_flags entry or by editing this file.
 *
 * Board: STM32L432KC (Arduino Core for STM32)
 * Target sleep current: <10 µA (see docs/POWER_BUDGET.md)
 */

#pragma once

// ---------------------------------------------------------------------------
// Firmware version
// ---------------------------------------------------------------------------
#define FW_VERSION_MAJOR   1
#define FW_VERSION_MINOR   0
#define FW_VERSION_PATCH   0
#define FW_VERSION_STR     "1.0.0"

// ---------------------------------------------------------------------------
// Feature enables (comment out to disable a feature at compile time)
// ---------------------------------------------------------------------------
#define FEATURE_TEMPERATURE_COMPENSATION   1   ///< Apply temp compensation to tilt
#define FEATURE_ADAPTIVE_FILTER            1   ///< Enable adaptive noise filter
#define FEATURE_BATTERY_MONITORING         1   ///< Enable battery ADC measurement
#define FEATURE_WATCHDOG                   1   ///< Enable IWDG hardware watchdog
#define FEATURE_SERIAL_DEBUG               1   ///< Enable UART debug output (disable in production!)
#define FEATURE_NOTECARD_I2C               1   ///< 1=I2C transport, 0=Serial transport
#define FEATURE_NVM_CONFIG                 1   ///< Persist config to emulated EEPROM
#define FEATURE_EVENT_BATCHING             0   ///< Batch event notes before sending

// ---------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------
#define PERIODIC_WAKEUP_INTERVAL_S     3600u   ///< RTC periodic wake-up interval (seconds)
#define NOTECARD_SYNC_TIMEOUT_MS       10000u  ///< Max wait for Notecard response (ms)
#define SENSOR_WARMUP_MS               50u     ///< Sensor stabilisation after power-on (ms)
#define WATCHDOG_TIMEOUT_MS            8000u   ///< IWDG reload period (ms); keep > main loop worst case
#define MIN_EVENT_INTERVAL_MS          5000u   ///< Minimum interval between event transmissions (debounce)

// ---------------------------------------------------------------------------
// IIS2ICLX inclinometer
// ---------------------------------------------------------------------------
#define IIS2ICLX_I2C_ADDR      0x6A           ///< SA0=0 → 0x6A; SA0=1 → 0x6B
#define IIS2ICLX_ODR_HZ        12             ///< Output data rate for tilt sampling (Hz)
#define IIS2ICLX_FS_G          2              ///< Full-scale: ±2 g (tilt sensor range)
#define IIS2ICLX_SAMPLES       32             ///< Number of samples averaged per measurement
#define IIS2ICLX_TILT_AXIS_X   1              ///< Which axis represents the tilt axis (1=X, 2=Y)

// ---------------------------------------------------------------------------
// LIS2DW12 accelerometer (motion / vibration event detection)
// ---------------------------------------------------------------------------
#define LIS2DW12_I2C_ADDR      0x19           ///< SA0=1 → 0x19; SA0=0 → 0x18
#define LIS2DW12_ODR_HZ        25             ///< ODR for motion detection
#define LIS2DW12_FS_G          4              ///< Full-scale ±4 g
#define LIS2DW12_WAKE_THRESHOLD_MG    250     ///< Wake-up threshold in milli-g
#define LIS2DW12_WAKE_DURATION_CYCLES 2       ///< Number of ODR cycles above threshold to trigger
#define LIS2DW12_TAP_THRESHOLD_MG     500     ///< Single-tap threshold in milli-g (if used)
#define LIS2DW12_HP_FILTER_CUTOFF     0       ///< High-pass filter cutoff (0=ODR/200, 1=ODR/100 …)

// ---------------------------------------------------------------------------
// SHT40 temperature / humidity sensor
// ---------------------------------------------------------------------------
#define SHT40_I2C_ADDR         0x44           ///< Default I2C address
#define SHT40_HEATER_ENABLED   0              ///< Enable on-chip heater (increases power)
#define SHT40_MEAS_MODE        0xFD           ///< High-precision measurement command

// ---------------------------------------------------------------------------
// Blues Wireless Notecard
// ---------------------------------------------------------------------------
#define NOTECARD_PRODUCT_UID   "com.your-company.your-project"  ///< TODO: Set Notehub product UID
#define NOTECARD_I2C_ADDR      0x17           ///< Notecard I2C address (fixed)
#define NOTECARD_BAUD_RATE     9600           ///< Baud rate when using Serial transport
#define NOTECARD_INBOUND_NOTE  "config.qi"    ///< Notehub inbound config note file
#define NOTECARD_STATUS_NOTE   "status.qo"   ///< Outbound status/telemetry note
#define NOTECARD_EVENT_NOTE    "event.qo"    ///< Outbound vibration event note
#define NOTECARD_MAX_QUEUE     10             ///< Max notes to queue before discarding

// ---------------------------------------------------------------------------
// Battery monitoring
// ---------------------------------------------------------------------------
#define BATT_ADC_RESOLUTION    12             ///< ADC bits (12 for STM32L4)
#define BATT_VREF_MV           3300           ///< MCU VDD reference in mV (3.3 V)
#define BATT_DIVIDER_R1        100            ///< Upper resistor of divider (kΩ) TODO
#define BATT_DIVIDER_R2        100            ///< Lower resistor of divider (kΩ) TODO
#define BATT_FULL_MV           4200           ///< 100 % voltage in mV (Li-ion)
#define BATT_EMPTY_MV          3000           ///< 0 % voltage in mV (Li-ion cut-off)
#define BATT_SAMPLES           4              ///< ADC oversampling count

// ---------------------------------------------------------------------------
// Adaptive filter
// ---------------------------------------------------------------------------
#define FILTER_ALPHA_STATIC    0.05f          ///< EMA alpha in static (low-noise) state
#define FILTER_ALPHA_DYNAMIC   0.30f          ///< EMA alpha in dynamic (motion) state
#define FILTER_MOTION_THRESH_MG  50           ///< Accel variance threshold to switch modes (milli-g)
#define FILTER_INIT_SAMPLES    16             ///< Samples used to initialise filter on cold start

// ---------------------------------------------------------------------------
// Temperature compensation
// ---------------------------------------------------------------------------
#define TEMP_COMP_ENABLED      FEATURE_TEMPERATURE_COMPENSATION
#define TEMP_COMP_REF_CELSIUS  25.0f          ///< Reference temperature for calibration
#define TEMP_COMP_COEFF_A      0.0f           ///< Linear coefficient (°/°C) TODO: calibrate
#define TEMP_COMP_COEFF_B      0.0f           ///< Quadratic coefficient (°/°C²) TODO: calibrate

// ---------------------------------------------------------------------------
// Transmission policy
// ---------------------------------------------------------------------------
#define TX_POLICY_PERIODIC_ENABLED   1        ///< Send hourly status note
#define TX_POLICY_EVENT_ENABLED      1        ///< Send note on vibration event
#define TX_POLICY_RETRY_COUNT        3        ///< Notecard send retries on failure
#define TX_POLICY_BACKOFF_MS         2000u    ///< Back-off between retries (ms)

// ---------------------------------------------------------------------------
// NVM / EEPROM emulation
// ---------------------------------------------------------------------------
#define NVM_MAGIC_NUMBER       0xA5A5A5A5UL  ///< Validity marker in NVM
#define NVM_CONFIG_VERSION     1              ///< Increment when struct layout changes
#define NVM_BASE_ADDRESS       0x00           ///< Start offset in emulated EEPROM

// ---------------------------------------------------------------------------
// Serial debug
// ---------------------------------------------------------------------------
#define DEBUG_BAUD_RATE        115200         ///< UART baud rate for debug output
#define DEBUG_SERIAL           Serial         ///< Serial object to use

// ---------------------------------------------------------------------------
// Compile-time sanity checks
// ---------------------------------------------------------------------------
#if PERIODIC_WAKEUP_INTERVAL_S < 60
#  error "PERIODIC_WAKEUP_INTERVAL_S must be at least 60 seconds"
#endif

#if WATCHDOG_TIMEOUT_MS < 1000
#  error "WATCHDOG_TIMEOUT_MS must be at least 1000 ms"
#endif
