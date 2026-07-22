/**
 * @file pins.h
 * @brief Board pin mapping for the SHM Tilt Sensor Node on STM32L432KC
 *
 * All hardware-dependent pin assignments are centralised here.
 * Update the values below to match your actual PCB layout.
 *
 * Nucleo-L432KC default Arduino pin names are provided as placeholders.
 * See STM32L432KC datasheet and your schematic for final assignments.
 *
 * TODO: Replace all "TODO" values with actual board connections.
 */

#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------------
// I2C bus (Wire) — sensors + Notecard (default)
// ---------------------------------------------------------------------------
/// SDA pin for the main I2C bus (Wire)
#define PIN_I2C_SDA        SDA     ///< TODO: e.g. PB7 on Nucleo-L432KC
/// SCL pin for the main I2C bus (Wire)
#define PIN_I2C_SCL        SCL     ///< TODO: e.g. PB6 on Nucleo-L432KC

// ---------------------------------------------------------------------------
// UART — Notecard Serial transport (only when FEATURE_NOTECARD_I2C == 0)
// ---------------------------------------------------------------------------
/// TX pin to Notecard RX
#define PIN_NOTECARD_TX    1       ///< TODO: PA9 / D1
/// RX pin from Notecard TX
#define PIN_NOTECARD_RX    0       ///< TODO: PA10 / D0

// ---------------------------------------------------------------------------
// LIS2DW12 interrupt output → MCU external interrupt input
// ---------------------------------------------------------------------------
/// INT1 from LIS2DW12 (wake-up / motion detection IRQ)
#define PIN_LIS2DW12_INT1  3       ///< TODO: e.g. PB3 / D13
/// INT2 from LIS2DW12 (optional second interrupt, e.g. tap/FIFO)
#define PIN_LIS2DW12_INT2  4       ///< TODO: optional, set to -1 if not connected

// ---------------------------------------------------------------------------
// IIS2ICLX interrupt output (optional – polled mode is also supported)
// ---------------------------------------------------------------------------
/// INT1 from IIS2ICLX (data-ready or FIFO threshold)
#define PIN_IIS2ICLX_INT1  5       ///< TODO: set to -1 to use polled mode

// ---------------------------------------------------------------------------
// Battery ADC
// ---------------------------------------------------------------------------
/// ADC input pin connected to battery voltage divider output
#define PIN_BATT_ADC       A0      ///< TODO: e.g. PA0 / A0

// ---------------------------------------------------------------------------
// Optional sensor power enable (active-high)
// ---------------------------------------------------------------------------
/// GPIO used to enable/cut power to sensors (for deep sleep)
/// Set to -1 if sensors are always powered.
#define PIN_SENSOR_PWR_EN  -1      ///< TODO: set to GPIO pin or leave as -1

// ---------------------------------------------------------------------------
// Notecard ATTN (attention) output → MCU interrupt (optional)
// ---------------------------------------------------------------------------
/// ATTN output from Notecard — signals inbound notes available
#define PIN_NOTECARD_ATTN  -1      ///< TODO: wire ATTN to an MCU GPIO or leave -1

// ---------------------------------------------------------------------------
// User LED (debug indicator, active-high)
// ---------------------------------------------------------------------------
#ifdef LED_BUILTIN
#  define PIN_STATUS_LED   LED_BUILTIN
#else
#  define PIN_STATUS_LED   13      ///< TODO: adjust to available LED GPIO
#endif

// ---------------------------------------------------------------------------
// Helper macros
// ---------------------------------------------------------------------------
/// Returns true if a pin number represents a valid (connected) GPIO
#define PIN_VALID(p)  ((p) >= 0)
