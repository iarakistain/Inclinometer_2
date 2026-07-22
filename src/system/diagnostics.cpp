/**
 * @file diagnostics.cpp
 * @brief System diagnostics implementation.
 *
 * The STM32 reset cause is determined by reading the RCC_CSR register flags
 * immediately after reset.  The flags are then cleared to avoid persisting
 * across subsequent resets.
 *
 * Error ring buffer: 8 entries, oldest overwritten when full.
 */

#include "diagnostics.h"
#include "../config/pins.h"
#include <string.h>

// ---------------------------------------------------------------------------
// Error ring buffer
// ---------------------------------------------------------------------------
#define ERR_BUF_SIZE  8u

static struct {
    ErrorCode_t code;
    uint16_t    ctx;
} s_err_buf[ERR_BUF_SIZE];

static uint8_t  s_err_head  = 0;
static uint8_t  s_err_count = 0;
static uint16_t s_total_errs = 0;
static ResetCause_t s_reset_cause = RESET_CAUSE_UNKNOWN;

// ---------------------------------------------------------------------------
void diag_init(void) {
    memset(s_err_buf, 0, sizeof(s_err_buf));
    s_err_head  = 0;
    s_err_count = 0;

    // Read and clear STM32 reset flags from RCC_CSR
#if defined(RCC_CSR_WWDGRSTF) || defined(RCC_CSR_IWDGRSTF)
    uint32_t csr = RCC->CSR;
    RCC->CSR |= RCC_CSR_RMVF;  // Clear reset flags

    if (csr & RCC_CSR_PWRRSTF) {
        s_reset_cause = RESET_CAUSE_POWER_ON;
    } else if ((csr & RCC_CSR_IWDGRSTF)
#  ifdef RCC_CSR_WWDGRSTF
               || (csr & RCC_CSR_WWDGRSTF)
#  endif
    ) {
        s_reset_cause = RESET_CAUSE_WATCHDOG;
        diag_log_error(ERR_WATCHDOG_RESET, 0);
    } else if (csr & RCC_CSR_SFTRSTF) {
        s_reset_cause = RESET_CAUSE_SOFTWARE;
    } else if (csr & RCC_CSR_PINRSTF) {
        s_reset_cause = RESET_CAUSE_PIN;
    } else if (csr & RCC_CSR_BORRSTF) {
        s_reset_cause = RESET_CAUSE_BROWNOUT;
    }
#else
    s_reset_cause = RESET_CAUSE_UNKNOWN;
#endif

#if FEATURE_SERIAL_DEBUG
    DEBUG_SERIAL.print(F("[DIAG] Reset cause: "));
    DEBUG_SERIAL.println(diag_reset_cause_str(s_reset_cause));
#endif
}

// ---------------------------------------------------------------------------
void diag_log_error(ErrorCode_t code, uint16_t ctx) {
    s_err_buf[s_err_head].code = code;
    s_err_buf[s_err_head].ctx  = ctx;
    s_err_head = (s_err_head + 1) % ERR_BUF_SIZE;
    if (s_err_count < ERR_BUF_SIZE) s_err_count++;
    s_total_errs++;

#if FEATURE_SERIAL_DEBUG
    DEBUG_SERIAL.print(F("[ERR] code=0x"));
    DEBUG_SERIAL.print(static_cast<uint8_t>(code), HEX);
    DEBUG_SERIAL.print(F(" ctx="));
    DEBUG_SERIAL.println(ctx);
#endif
}

// ---------------------------------------------------------------------------
void diag_clear_errors(void) {
    memset(s_err_buf, 0, sizeof(s_err_buf));
    s_err_head  = 0;
    s_err_count = 0;
}

// ---------------------------------------------------------------------------
ErrorCode_t diag_last_error(void) {
    if (s_err_count == 0) return ERR_NONE;
    uint8_t prev = (s_err_head + ERR_BUF_SIZE - 1) % ERR_BUF_SIZE;
    return s_err_buf[prev].code;
}

// ---------------------------------------------------------------------------
uint16_t diag_error_count(void) {
    return s_total_errs;
}

// ---------------------------------------------------------------------------
ResetCause_t diag_reset_cause(void) {
    return s_reset_cause;
}

// ---------------------------------------------------------------------------
const char *diag_reset_cause_str(ResetCause_t cause) {
    switch (cause) {
        case RESET_CAUSE_POWER_ON:  return "POWER_ON";
        case RESET_CAUSE_WATCHDOG:  return "WATCHDOG";
        case RESET_CAUSE_SOFTWARE:  return "SOFTWARE";
        case RESET_CAUSE_PIN:       return "PIN_RESET";
        case RESET_CAUSE_BROWNOUT:  return "BROWNOUT";
        default:                    return "UNKNOWN";
    }
}

// ---------------------------------------------------------------------------
void diag_blink(uint8_t count, uint16_t on_ms, uint16_t off_ms) {
    if (!PIN_VALID(PIN_STATUS_LED)) return;
    for (uint8_t i = 0; i < count; i++) {
        digitalWrite(PIN_STATUS_LED, HIGH);
        delay(on_ms);
        digitalWrite(PIN_STATUS_LED, LOW);
        if (i < count - 1) delay(off_ms);
    }
}

// ---------------------------------------------------------------------------
void diag_print_report(uint32_t uptime_s, const char *uid_hex) {
#if FEATURE_SERIAL_DEBUG
    DEBUG_SERIAL.println(F("=== DIAGNOSTICS REPORT ==="));
    DEBUG_SERIAL.print(F("FW:        ")); DEBUG_SERIAL.println(F(FW_VERSION_STR));
    DEBUG_SERIAL.print(F("UID:       ")); DEBUG_SERIAL.println(uid_hex ? uid_hex : "N/A");
    DEBUG_SERIAL.print(F("Uptime:    ")); DEBUG_SERIAL.print(uptime_s);
    DEBUG_SERIAL.println(F(" s"));
    DEBUG_SERIAL.print(F("Reset:     "));
    DEBUG_SERIAL.println(diag_reset_cause_str(s_reset_cause));
    DEBUG_SERIAL.print(F("Errors:    ")); DEBUG_SERIAL.println(s_total_errs);
    if (s_err_count > 0) {
        DEBUG_SERIAL.println(F("Error log (most recent last):"));
        for (uint8_t i = 0; i < s_err_count; i++) {
            uint8_t idx = (s_err_head + ERR_BUF_SIZE - s_err_count + i) % ERR_BUF_SIZE;
            DEBUG_SERIAL.print(F("  ["));
            DEBUG_SERIAL.print(i);
            DEBUG_SERIAL.print(F("] code=0x"));
            DEBUG_SERIAL.print(static_cast<uint8_t>(s_err_buf[idx].code), HEX);
            DEBUG_SERIAL.print(F(" ctx="));
            DEBUG_SERIAL.println(s_err_buf[idx].ctx);
        }
    }
    DEBUG_SERIAL.println(F("=========================="));
#else
    (void)uptime_s; (void)uid_hex;
#endif
}
