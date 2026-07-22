/**
 * @file main.cpp
 * @brief SHM Tilt Sensor Node — main Arduino entry point.
 *
 * Target MCU:  STM32L432KC (Nucleo-L432KC or custom board)
 * Arduino Core: STM32duino (https://github.com/stm32duino/Arduino_Core_STM32)
 *
 * Hardware:
 *   - IIS2ICLX  dual-axis inclinometer (I2C, 0x6A)
 *   - LIS2DW12  accelerometer / vibration detect (I2C, 0x19)
 *   - SHT40     temperature+humidity sensor (I2C, 0x44)
 *   - Blues Wireless Notecard (I2C, 0x17)
 *
 * Overview:
 *   setup() initialises all hardware and transitions to SLEEP.
 *   loop()  calls scheduler.run() which implements the full state machine:
 *     SLEEP → (RTC or ACCEL interrupt) → MEASURE/EVENT_CAPTURE
 *           → TRANSMIT → CONFIG_SYNC → SLEEP
 *
 * See README.md for full architecture documentation.
 * See docs/POWER_BUDGET.md for sleep current analysis and assumptions.
 *
 * @version 1.0.0
 * @date    2024
 */

#include <Arduino.h>
#include <Wire.h>

#include "system/scheduler.h"
#include "system/diagnostics.h"
#include "config/config.h"

// ---------------------------------------------------------------------------
// Global scheduler instance (static allocation — no heap)
// ---------------------------------------------------------------------------
static Scheduler g_scheduler;

// ---------------------------------------------------------------------------
void setup(void) {
    // Diagnostics init first (detects reset cause from RCC flags)
    diag_init();

    // Boot indicator: 2 short blinks
    // (LED initialised inside hal_init via Scheduler::setup)
    // Scheduler::setup handles all peripheral and module initialisation
    g_scheduler.setup();
}

// ---------------------------------------------------------------------------
void loop(void) {
    // The scheduler implements a blocking state machine.
    // It will enter low-power STOP2 sleep and only return from run()
    // after a wake interrupt (RTC or ACCEL), then re-enter sleep after
    // completing the measurement and transmission cycle.
    //
    // This keeps the main loop minimal and the code path deterministic.
    g_scheduler.run();
}
