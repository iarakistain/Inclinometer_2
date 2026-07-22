/**
 * @file iis2iclx.h
 * @brief Driver for the ST IIS2ICLX dual-axis MEMS inclinometer.
 *
 * The IIS2ICLX is a high-accuracy ±0.5 g dual-axis inclinometer designed
 * for fixed-tilt measurement. This driver:
 *   - Configures ODR, full-scale, and filter bandwidth
 *   - Reads burst acceleration samples from the FIFO or output registers
 *   - Computes roll/pitch angle from the gravity vector
 *   - Exposes raw and filtered sample buffers for the adaptive filter
 *
 * Communication: I2C (Wire) — configurable address via SA0 pin.
 *
 * Reference: AN5424, AN5369 (ST application notes for IIS2ICLX)
 */

#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <stdint.h>
#include <stdbool.h>
#include "../config/config.h"

// ---------------------------------------------------------------------------
// Register map (abbreviated – only registers used by this driver)
// ---------------------------------------------------------------------------
namespace IIS2ICLX_REG {
    constexpr uint8_t WHO_AM_I          = 0x0F;  ///< Should return 0x6B
    constexpr uint8_t CTRL1_XL          = 0x10;  ///< XL ODR/FS config
    constexpr uint8_t CTRL3_C           = 0x12;  ///< Boot/BDU/IF_INC
    constexpr uint8_t CTRL4_C           = 0x13;  ///< I2C disable, LPF1 sel
    constexpr uint8_t CTRL5_C           = 0x14;  ///< ST/self-test mode
    constexpr uint8_t CTRL6_C           = 0x15;  ///< XL high-perf / LPF2 sel
    constexpr uint8_t CTRL7_G           = 0x16;  ///< Unused (no gyro in IIS2ICLX)
    constexpr uint8_t STATUS_REG        = 0x1E;  ///< XLDA, GDA, TDA bits
    constexpr uint8_t OUT_TEMP_L        = 0x20;  ///< Temperature LSB
    constexpr uint8_t OUT_TEMP_H        = 0x21;  ///< Temperature MSB
    constexpr uint8_t OUTX_L_XL        = 0x28;  ///< X acceleration LSB
    constexpr uint8_t OUTX_H_XL        = 0x29;
    constexpr uint8_t OUTY_L_XL        = 0x2A;  ///< Y acceleration LSB
    constexpr uint8_t OUTY_H_XL        = 0x2B;
    constexpr uint8_t INT1_CTRL         = 0x0D;  ///< INT1 pin function
    constexpr uint8_t INT2_CTRL         = 0x0E;  ///< INT2 pin function
    constexpr uint8_t FIFO_CTRL3        = 0x09;  ///< FIFO BDR for XL
    constexpr uint8_t FIFO_CTRL4        = 0x0A;  ///< FIFO mode
    constexpr uint8_t FIFO_STATUS1      = 0x3A;  ///< FIFO sample count LSB
    constexpr uint8_t FIFO_DATA_OUT_TAG = 0x78;  ///< FIFO output tag byte
    constexpr uint8_t FIFO_DATA_OUT_X_L = 0x79;  ///< FIFO output data X_L
}

// ---------------------------------------------------------------------------
// Data structures
// ---------------------------------------------------------------------------

/// Raw 16-bit dual-axis output from IIS2ICLX
struct IIS2ICLX_RawSample {
    int16_t x;    ///< X-axis raw count
    int16_t y;    ///< Y-axis raw count
    int16_t temp; ///< On-chip temperature raw count
};

/// Processed tilt measurement
struct IIS2ICLX_TiltResult {
    float   tilt_x_deg;   ///< Tilt angle on X-axis (degrees)
    float   tilt_y_deg;   ///< Tilt angle on Y-axis (degrees)
    float   accel_x_g;    ///< Calibrated acceleration X (g)
    float   accel_y_g;    ///< Calibrated acceleration Y (g)
    float   chip_temp_c;  ///< On-chip temperature (°C)
    bool    valid;        ///< true if data is fresh and within range
};

// ---------------------------------------------------------------------------
// IIS2ICLX driver class
// ---------------------------------------------------------------------------

/**
 * @brief Driver class for IIS2ICLX inclinometer.
 *
 * Usage:
 * @code
 *   IIS2ICLX incl;
 *   incl.begin(&Wire, IIS2ICLX_I2C_ADDR);
 *   IIS2ICLX_TiltResult r = incl.measureTilt();
 * @endcode
 */
class IIS2ICLX {
public:
    IIS2ICLX();

    /**
     * @brief Initialise the IIS2ICLX on the given I2C bus.
     *
     * Verifies WHO_AM_I, configures ODR/FS and filter, then leaves sensor
     * in normal acquisition mode.
     *
     * @param wire        Pointer to Wire instance (default Wire).
     * @param i2c_addr    7-bit I2C address (0x6A or 0x6B).
     * @return true on success, false if device not found / config error.
     */
    bool begin(TwoWire *wire = &Wire,
               uint8_t i2c_addr = IIS2ICLX_I2C_ADDR);

    /**
     * @brief Check if a new sample is available (XLDA bit in STATUS_REG).
     * @return true if data-ready.
     */
    bool dataReady(void);

    /**
     * @brief Read a single raw XY + temperature sample.
     * @param[out] sample  Filled with raw counts on success.
     * @return true on success.
     */
    bool readRaw(IIS2ICLX_RawSample &sample);

    /**
     * @brief Acquire @p count raw samples into @p buf (busy-wait loop).
     *
     * Samples are read at the configured ODR. Caller must ensure buf is
     * large enough for count entries.
     *
     * @param buf    Output buffer.
     * @param count  Number of samples.
     * @return       Number of samples successfully read.
     */
    uint16_t burstSample(IIS2ICLX_RawSample *buf, uint16_t count);

    /**
     * @brief Compute averaged + calibrated tilt from @p count raw samples.
     *
     * Averages all samples, applies sensitivity calibration, and computes
     * arcsin-based angle on the configured tilt axis.
     *
     * @param buf    Array of raw samples.
     * @param count  Number of samples in buf.
     * @return       Computed tilt result.
     */
    IIS2ICLX_TiltResult computeTilt(const IIS2ICLX_RawSample *buf,
                                    uint16_t count);

    /**
     * @brief High-level convenience: sample + compute in one call.
     * @return Computed tilt result (IIS2ICLX_SAMPLES averaged).
     */
    IIS2ICLX_TiltResult measureTilt(void);

    /**
     * @brief Convert a single raw reading to g-force.
     * @param raw  Raw 16-bit signed count.
     * @return     Acceleration in g.
     */
    float rawToG(int16_t raw) const;

    /**
     * @brief Convert raw temperature count to Celsius.
     * @param raw  Raw 16-bit signed temperature.
     * @return     Temperature in °C.
     */
    float rawToTemp(int16_t raw) const;

    /**
     * @brief Perform a software reset (BOOT bit) and re-configure.
     * @return true on success.
     */
    bool reset(void);

    /**
     * @brief Power-down the sensor (ODR = 0).
     *
     * Reduces standby current to ~3 µA. Call before MCU enters STOP mode.
     */
    void powerDown(void);

    /**
     * @brief Wake the sensor from power-down at the configured ODR.
     */
    void powerUp(void);

    /** @return Most recent WHO_AM_I value (0x6B expected). */
    uint8_t whoAmI(void);

private:
    TwoWire *_wire;
    uint8_t  _addr;
    float    _sensitivity;    ///< LSB/g based on FS setting
    uint8_t  _ctrl1_shadow;  ///< Shadow of CTRL1_XL for power control

    uint8_t  readReg(uint8_t reg);
    bool     writeReg(uint8_t reg, uint8_t val);
    bool     readBurst(uint8_t reg, uint8_t *buf, uint8_t len);
    bool     configure(void);
};
