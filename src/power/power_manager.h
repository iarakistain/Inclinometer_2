/**
 * @file power_manager.h
 * @brief Power management module for battery-powered SHM tilt sensor.
 *
 * Responsibilities:
 *   - Battery ADC measurement and state-of-charge estimation
 *   - Coordinating peripheral power-down before MCU sleep
 *   - Restoring peripheral state after wake
 *   - Power-budget tracking (energy counters for diagnostics)
 *
 * Target sleep current: <10 µA (see docs/POWER_BUDGET.md for assumptions).
 *
 * Power optimisation checklist (compile-time):
 *   [x] STOP2 mode (1.6 µA typical MCU core)
 *   [x] Sensor power-down before sleep (IIS2ICLX, SHT40)
 *   [x] LIS2DW12 in low-power ODR with wake interrupt only
 *   [x] Unused GPIO configured as analog input
 *   [x] HSI/PLL off in STOP2 (only LSE for RTC)
 *   [x] Wire disabled before sleep, re-enabled after wake
 *   [x] UART disabled before sleep (FEATURE_SERIAL_DEBUG)
 *   [ ] Sensor power rail switch (requires PIN_SENSOR_PWR_EN)
 *   [ ] Notecard powered off between transmissions (requires hardware switch)
 */

#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <stdbool.h>
#include "../config/config.h"
#include "../hal/hal_stm32.h"
#include "../sensors/iis2iclx.h"
#include "../sensors/lis2dw12.h"
#include "../sensors/sht40.h"

// ---------------------------------------------------------------------------
// Battery state
// ---------------------------------------------------------------------------

/// Battery state-of-charge and voltage summary
struct BatteryStatus {
    float    voltage_mv;     ///< Measured battery voltage in mV
    uint8_t  percent;        ///< Estimated state of charge (0–100 %)
    bool     low_battery;    ///< true when below ~10 % SoC
    bool     critical;       ///< true when below ~3 %  SoC (shutdown recommended)
    bool     valid;          ///< true if ADC reading was valid
};

// ---------------------------------------------------------------------------
// Power manager class
// ---------------------------------------------------------------------------

/**
 * @brief Manages battery monitoring and coordinated sleep/wake cycles.
 *
 * Usage:
 * @code
 *   PowerManager pm;
 *   pm.begin(&incl, &accel, &sht);
 *   pm.measureBattery();
 *   // ... do work ...
 *   pm.prepareForSleep();
 *   WakeSource_t ws = hal_sleep_until_wake();
 *   pm.resumeFromSleep();
 * @endcode
 */
class PowerManager {
public:
    PowerManager();

    /**
     * @brief Initialise power manager.
     *
     * Configures battery ADC pin (no peripheral pointers required – those
     * are optional helpers for coordinated power-down).
     *
     * @param incl  Pointer to IIS2ICLX instance (may be nullptr).
     * @param accel Pointer to LIS2DW12 instance (may be nullptr).
     * @param sht   Pointer to SHT40 instance (may be nullptr).
     */
    void begin(IIS2ICLX *incl, LIS2DW12 *accel, SHT40 *sht);

    /**
     * @brief Measure battery voltage and update internal BatteryStatus.
     *
     * Performs BATT_SAMPLES ADC oversampled reads, applies voltage divider
     * formula, and computes SoC via a simple linear model.
     *
     * @return Current battery status.
     */
    BatteryStatus measureBattery(void);

    /**
     * @brief Return the last measured battery status without re-measuring.
     * @return Cached BatteryStatus.
     */
    BatteryStatus getBatteryStatus(void) const;

    /**
     * @brief Prepare all peripherals for low-power STOP2 sleep.
     *
     * Sequence:
     *   1. Power-down IIS2ICLX (ODR → 0)
     *   2. Power-down SHT40 (no-op, auto power-down)
     *   3. Disable Wire (saves ~1 µA pull-up current)
     *   4. Disable UART (if debug serial is enabled)
     *   5. Switch sensor power rail off (if PIN_SENSOR_PWR_EN is valid)
     *   6. Configure PIN_STATUS_LED as output-low
     */
    void prepareForSleep(void);

    /**
     * @brief Restore peripherals after MCU wakes from STOP2.
     *
     * Reverse of prepareForSleep() — re-enables power rail, I2C, UART,
     * then calls powerUp() on each sensor.
     */
    void resumeFromSleep(void);

    /**
     * @brief Return whether battery is critically low (< ~5 %).
     *
     * Firmware should skip non-essential operations and transmit a
     * low-battery alert when this returns true.
     */
    bool isCriticalBattery(void) const;

private:
    IIS2ICLX     *_incl;
    LIS2DW12     *_accel;
    SHT40        *_sht;
    BatteryStatus _batt;

    uint16_t readADCRaw(void);
    float    adcRawToVoltage(uint16_t raw);
    uint8_t  voltageToPercent(float voltage_mv);
};
