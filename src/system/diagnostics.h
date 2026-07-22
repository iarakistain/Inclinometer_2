/**
 * @file diagnostics.h
 * @brief System diagnostics, error logging, and watchdog management.
 *
 * Provides:
 *   - Reset-cause detection (power-on, watchdog, software, pin)
 *   - Simple ring-buffer error log (stored in SRAM, not persistent)
 *   - LED blink patterns for status indication (low overhead)
 *   - Uptime tracking independent of millis() overflow
 *
 * All diagnostic output is conditional on FEATURE_SERIAL_DEBUG.
 */

#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <stdbool.h>
#include "../config/config.h"

// ---------------------------------------------------------------------------
// Error codes
// ---------------------------------------------------------------------------

typedef enum {
    ERR_NONE               = 0x00,
    ERR_SENSOR_IIS2ICLX    = 0x01,
    ERR_SENSOR_LIS2DW12    = 0x02,
    ERR_SENSOR_SHT40       = 0x03,
    ERR_NOTECARD_INIT      = 0x04,
    ERR_NOTECARD_TX        = 0x05,
    ERR_NOTECARD_RX        = 0x06,
    ERR_NVM_LOAD           = 0x07,
    ERR_NVM_SAVE           = 0x08,
    ERR_FILTER_DIVERGE     = 0x09,
    ERR_BATT_CRITICAL      = 0x0A,
    ERR_WATCHDOG_RESET     = 0x0B,
} ErrorCode_t;

// ---------------------------------------------------------------------------
// Reset cause
// ---------------------------------------------------------------------------

typedef enum {
    RESET_CAUSE_UNKNOWN    = 0,
    RESET_CAUSE_POWER_ON   = 1,
    RESET_CAUSE_WATCHDOG   = 2,
    RESET_CAUSE_SOFTWARE   = 3,
    RESET_CAUSE_PIN        = 4,
    RESET_CAUSE_BROWNOUT   = 5,
} ResetCause_t;

// ---------------------------------------------------------------------------
// Diagnostics API
// ---------------------------------------------------------------------------

/**
 * @brief Initialise the diagnostics module.
 *
 * Reads the RCC reset cause flags (cleared after reading) and logs the
 * reset cause to the debug UART.
 */
void diag_init(void);

/**
 * @brief Log an error code to the ring buffer and optionally print it.
 *
 * @param code  Error code.
 * @param ctx   Optional context value (e.g. sensor read count, return code).
 */
void diag_log_error(ErrorCode_t code, uint16_t ctx);

/**
 * @brief Clear all logged errors.
 */
void diag_clear_errors(void);

/**
 * @brief Return the most recent error code (or ERR_NONE if empty).
 */
ErrorCode_t diag_last_error(void);

/**
 * @brief Return the total number of errors logged since boot.
 */
uint16_t diag_error_count(void);

/**
 * @brief Return the detected reset cause.
 */
ResetCause_t diag_reset_cause(void);

/**
 * @brief Return a pointer to a static string for the reset cause.
 */
const char *diag_reset_cause_str(ResetCause_t cause);

/**
 * @brief Blink the status LED in a pattern to indicate a status code.
 *
 * Blocks for the duration of the blink sequence.  Uses the LED at
 * PIN_STATUS_LED.
 *
 * @param count    Number of blinks.
 * @param on_ms    LED on duration per blink (ms).
 * @param off_ms   LED off duration per blink (ms).
 */
void diag_blink(uint8_t count, uint16_t on_ms, uint16_t off_ms);

/**
 * @brief Print a full diagnostics report to the debug UART.
 *
 * Includes firmware version, UID, reset cause, error log, uptime,
 * battery status, and memory usage.
 *
 * @param uptime_s   Current uptime in seconds.
 * @param uid_hex    Device UID hex string.
 */
void diag_print_report(uint32_t uptime_s, const char *uid_hex);
