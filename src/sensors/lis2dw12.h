/**
 * @file lis2dw12.h
 * @brief Driver for the ST LIS2DW12 ultra-low-power accelerometer.
 *
 * The LIS2DW12 is used exclusively for:
 *   - Wake-up / motion event detection (generates INT1 interrupt to MCU)
 *   - Optionally: short-burst vibration capture after event wake
 *
 * The device is configured in low-power mode-1 (12.5 Hz ODR, 14 µA typ.)
 * when idle, and switches to the interrupt path to wake the MCU.  The
 * companion IIS2ICLX performs the high-accuracy tilt measurement.
 *
 * Communication: I2C (Wire).
 *
 * Reference: DS12441 Rev 6, AN5038 (ST application note).
 */

#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <stdint.h>
#include <stdbool.h>
#include "../config/config.h"

// ---------------------------------------------------------------------------
// Register map
// ---------------------------------------------------------------------------
namespace LIS2DW12_REG {
    constexpr uint8_t OUT_T_L       = 0x0D;
    constexpr uint8_t OUT_T_H       = 0x0E;
    constexpr uint8_t WHO_AM_I      = 0x0F;  ///< Expected 0x44
    constexpr uint8_t CTRL1         = 0x20;  ///< ODR + LP/HP mode
    constexpr uint8_t CTRL2         = 0x21;  ///< BDU, IF_ADD_INC, I2C_DISABLE
    constexpr uint8_t CTRL3         = 0x22;  ///< INT polarity / DRDY-mask
    constexpr uint8_t CTRL4_INT1    = 0x23;  ///< INT1 routed signals
    constexpr uint8_t CTRL5_INT2    = 0x24;  ///< INT2 routed signals
    constexpr uint8_t CTRL6         = 0x25;  ///< FS, BW_FILT, low-noise
    constexpr uint8_t STATUS        = 0x27;
    constexpr uint8_t OUT_X_L       = 0x28;
    constexpr uint8_t OUT_X_H       = 0x29;
    constexpr uint8_t OUT_Y_L       = 0x2A;
    constexpr uint8_t OUT_Y_H       = 0x2B;
    constexpr uint8_t OUT_Z_L       = 0x2C;
    constexpr uint8_t OUT_Z_H       = 0x2D;
    constexpr uint8_t FIFO_CTRL     = 0x2E;
    constexpr uint8_t FIFO_SAMPLES  = 0x2F;
    constexpr uint8_t TAP_THS_X     = 0x30;
    constexpr uint8_t TAP_THS_Y     = 0x31;
    constexpr uint8_t TAP_THS_Z     = 0x32;
    constexpr uint8_t INT_DUR       = 0x33;  ///< Tap/double-tap duration
    constexpr uint8_t WAKE_UP_THS   = 0x34;  ///< Wake-up threshold
    constexpr uint8_t WAKE_UP_DUR   = 0x35;  ///< Wake-up duration
    constexpr uint8_t FREE_FALL     = 0x36;
    constexpr uint8_t STATUS_DUP    = 0x37;
    constexpr uint8_t WAKE_UP_SRC   = 0x38;  ///< Wake-up source register
    constexpr uint8_t TAP_SRC       = 0x39;
    constexpr uint8_t SIXD_SRC      = 0x3A;
    constexpr uint8_t ALL_INT_SRC   = 0x3B;
    constexpr uint8_t X_OFS_USR     = 0x3C;  ///< User offset X
    constexpr uint8_t Y_OFS_USR     = 0x3D;
    constexpr uint8_t Z_OFS_USR     = 0x3E;
    constexpr uint8_t CTRL7         = 0x3F;  ///< INT enable, USR_OFF
}

// ---------------------------------------------------------------------------
// Data structures
// ---------------------------------------------------------------------------

/// Raw 16-bit XYZ output from LIS2DW12
struct LIS2DW12_RawSample {
    int16_t x;   ///< X-axis raw count (14-bit signed, left-aligned)
    int16_t y;
    int16_t z;
};

/// Processed XYZ in g
struct LIS2DW12_AccelSample {
    float x_g;
    float y_g;
    float z_g;
    bool  valid;
};

/// Wake-up event metadata
struct LIS2DW12_WakeEvent {
    bool    wake_x;        ///< Motion detected on X axis
    bool    wake_y;        ///< Motion detected on Y axis
    bool    wake_z;        ///< Motion detected on Z axis
    bool    free_fall;     ///< Free-fall detected
    float   peak_accel_g;  ///< Approximate peak magnitude (g)
    uint8_t raw_src;       ///< Raw WAKE_UP_SRC register for diagnostics
};

// ---------------------------------------------------------------------------
// Driver class
// ---------------------------------------------------------------------------

/**
 * @brief Driver class for LIS2DW12 accelerometer.
 *
 * Usage:
 * @code
 *   LIS2DW12 accel;
 *   accel.begin(&Wire, LIS2DW12_I2C_ADDR);
 *   accel.configureWakeInterrupt();
 *   // ... attach INT1 ISR via hal_register_wake_pin ...
 *   LIS2DW12_WakeEvent evt = accel.readWakeEvent();
 * @endcode
 */
class LIS2DW12 {
public:
    LIS2DW12();

    /**
     * @brief Initialise the LIS2DW12 on the given I2C bus.
     *
     * Verifies WHO_AM_I, performs software reset, sets ODR/FS/BW.
     *
     * @param wire      Pointer to Wire instance.
     * @param i2c_addr  7-bit I2C address (0x18 or 0x19).
     * @return true on success.
     */
    bool begin(TwoWire *wire = &Wire,
               uint8_t i2c_addr = LIS2DW12_I2C_ADDR);

    /**
     * @brief Configure INT1 to assert on wake-up / motion detection.
     *
     * Sets threshold and duration from config.h (LIS2DW12_WAKE_THRESHOLD_MG
     * and LIS2DW12_WAKE_DURATION_CYCLES), routes wake-up to INT1 pin.
     *
     * @return true on success.
     */
    bool configureWakeInterrupt(void);

    /**
     * @brief Read and clear the wake-up source register.
     * @param[out] evt  Filled with event details.
     * @return true if a valid wake event was present.
     */
    bool readWakeEvent(LIS2DW12_WakeEvent &evt);

    /**
     * @brief Read a single XYZ acceleration sample.
     * @param[out] sample  Filled on success.
     * @return true on success.
     */
    bool readAccel(LIS2DW12_AccelSample &sample);

    /**
     * @brief Capture a short burst of N samples (for post-event capture).
     * @param buf    Output buffer (caller allocates).
     * @param count  Number of samples to capture.
     * @return       Actual number of samples captured.
     */
    uint16_t burstCapture(LIS2DW12_AccelSample *buf, uint16_t count);

    /**
     * @brief Put LIS2DW12 into shutdown (ODR=0, ~50 nA).
     *
     * Note: interrupt detection also stops. Only use for full system
     * off states. For normal sleep, keep ODR at 12.5 Hz to retain
     * wake capability.
     */
    void powerDown(void);

    /**
     * @brief Wake from shutdown and re-arm wake interrupt.
     */
    void powerUp(void);

    /**
     * @brief Perform software reset.
     * @return true on success.
     */
    bool reset(void);

    /** @return WHO_AM_I register value (0x44 expected). */
    uint8_t whoAmI(void);

    /**
     * @brief Convert raw 14-bit (left-aligned in 16-bit) to g.
     * @param raw  Left-aligned raw value.
     * @return     Acceleration in g.
     */
    float rawToG(int16_t raw) const;

private:
    TwoWire *_wire;
    uint8_t  _addr;
    float    _sensitivity;    ///< g/LSB based on FS (14-bit left-aligned)
    uint8_t  _ctrl1_shadow;

    uint8_t  readReg(uint8_t reg);
    bool     writeReg(uint8_t reg, uint8_t val);
    bool     readBurst(uint8_t reg, uint8_t *buf, uint8_t len);
    bool     configure(void);
};
