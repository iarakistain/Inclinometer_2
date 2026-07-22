/**
 * @file hal_stm32.h
 * @brief Hardware Abstraction Layer for STM32L432 (Arduino Core)
 *
 * Provides wrappers around platform-specific operations:
 *   - RTC-based periodic wake-up (LPTIM or RTC alarm)
 *   - STOP 2 low-power sleep entry/exit
 *   - Independent Watchdog (IWDG) control
 *   - Microsecond / millisecond delay helpers
 *   - GPIO-triggered external interrupt registration
 *   - Unique device ID extraction
 *
 * All blocking delays call the watchdog to prevent unintended resets
 * during expected long waits (sensor warm-up, Notecard I/O).
 */

#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <stdbool.h>

// ---------------------------------------------------------------------------
// Wake-source enumeration
// ---------------------------------------------------------------------------
/// Identifies what caused the MCU to wake from low-power sleep
typedef enum {
    WAKE_SOURCE_UNKNOWN    = 0x00,  ///< Undetermined / power-on
    WAKE_SOURCE_RTC        = 0x01,  ///< RTC periodic alarm
    WAKE_SOURCE_ACCEL      = 0x02,  ///< LIS2DW12 motion interrupt
    WAKE_SOURCE_NOTECARD   = 0x04,  ///< Notecard ATTN signal
    WAKE_SOURCE_WATCHDOG   = 0x08,  ///< IWDG-triggered reset (diagnostic)
    WAKE_SOURCE_PIN        = 0x10,  ///< Generic GPIO wake (debug / test)
} WakeSource_t;

// ---------------------------------------------------------------------------
// HAL API
// ---------------------------------------------------------------------------

/**
 * @brief Initialise STM32L4 clocks, GPIO defaults, and optional debug UART.
 *
 * Must be called first in setup() before any peripheral initialisation.
 * Configures the main oscillator, enables LSE for RTC (32.768 kHz crystal
 * assumed), and sets all unused GPIOs to analog-input mode to minimise
 * leakage current.
 */
void hal_init(void);

/**
 * @brief Configure and start the RTC periodic alarm.
 *
 * Uses the STM32 RTC WKUP timer fed from LSE to generate a wake-up
 * interrupt every @p seconds seconds. Safe to call after every wake to
 * re-arm the timer.
 *
 * @param seconds  Wake-up period in seconds (1 – 131072).
 * @return true on success, false if RTC setup failed.
 */
bool hal_rtc_set_wakeup(uint32_t seconds);

/**
 * @brief Enter STOP 2 low-power mode and block until a wake interrupt fires.
 *
 * Disables all non-essential peripherals, enables the MCU wake sources
 * (RTC WKUP, configured EXTIs), then calls STM32 HAL_PWREx_EnterSTOP2Mode().
 *
 * On return, peripherals and clocks are reinitialised automatically via
 * SystemClock_Config() and Wire/Serial re-initialisation hooks.
 *
 * @return  Bitmask of @ref WakeSource_t values describing what fired.
 */
WakeSource_t hal_sleep_until_wake(void);

/**
 * @brief Force an immediate wakeup / abort sleep (for testing/debug).
 */
void hal_abort_sleep(void);

/**
 * @brief Arm an EXTI interrupt on a GPIO pin.
 *
 * @param pin       Arduino pin number.
 * @param mode      RISING, FALLING, or CHANGE.
 * @param source    Wake-source bit to set when this pin fires.
 * @param isr       Optional ISR callback (may be nullptr for bare wakeup).
 */
void hal_register_wake_pin(int pin, int mode, WakeSource_t source,
                            void (*isr)(void));

/**
 * @brief Deregister (detach) a previously armed EXTI interrupt.
 *
 * @param pin  Arduino pin number.
 */
void hal_deregister_wake_pin(int pin);

// ---------------------------------------------------------------------------
// Watchdog
// ---------------------------------------------------------------------------

/**
 * @brief Configure and start the Independent Watchdog (IWDG).
 *
 * @param timeout_ms  Watchdog period in milliseconds (max ~26 s on LSI).
 */
void hal_watchdog_init(uint32_t timeout_ms);

/**
 * @brief Reload (kick) the watchdog timer to prevent a reset.
 *
 * Call at least once per @c timeout_ms period from all code paths
 * that can block (sensor reads, Notecard I/O, sleep entry/exit).
 */
void hal_watchdog_feed(void);

// ---------------------------------------------------------------------------
// Delay helpers that also feed the watchdog
// ---------------------------------------------------------------------------

/**
 * @brief Watchdog-safe delay in milliseconds.
 * @param ms  Delay duration.
 */
void hal_delay_ms(uint32_t ms);

// ---------------------------------------------------------------------------
// Unique device ID
// ---------------------------------------------------------------------------

/**
 * @brief Copy the 96-bit STM32 unique device ID into @p buf as a hex string.
 *
 * Guaranteed to be 24 hex characters + null terminator (25 bytes).
 * @p buf must be at least 25 bytes.
 *
 * @param buf  Output buffer (min 25 bytes).
 */
void hal_get_uid_hex(char *buf);

// ---------------------------------------------------------------------------
// System reset
// ---------------------------------------------------------------------------

/**
 * @brief Perform a software system reset (NVIC_SystemReset).
 */
void hal_system_reset(void);

// ---------------------------------------------------------------------------
// Last wake source query
// ---------------------------------------------------------------------------

/**
 * @brief Return the wake-source bitmask from the most recent sleep cycle.
 * @return Bitmask of @ref WakeSource_t values.
 */
WakeSource_t hal_get_wake_source(void);

/**
 * @brief Return a human-readable string describing the last wake source.
 * @return Pointer to a static string (do not free).
 */
const char *hal_wake_source_str(WakeSource_t src);
