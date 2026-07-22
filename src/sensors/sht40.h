/**
 * @file sht40.h
 * @brief Driver for the Sensirion SHT40 temperature and humidity sensor.
 *
 * The SHT40 provides:
 *   - High-accuracy temperature (±0.2 °C typical)
 *   - Relative humidity (±1.8 % RH)
 *   - Optional on-chip heater for condensation removal (increases power)
 *
 * Communication: I2C (Wire), fixed address 0x44 (ADDR pin = VSS).
 * Measurement is triggered by a command byte; result is read after ~10 ms.
 *
 * Reference: Sensirion SHT4x datasheet (Version 5).
 */

#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <stdint.h>
#include <stdbool.h>
#include "../config/config.h"

// ---------------------------------------------------------------------------
// Measurement commands
// ---------------------------------------------------------------------------
namespace SHT40_CMD {
    constexpr uint8_t MEAS_HIGH_PREC     = 0xFD;  ///< High-precision, no heater (10 ms)
    constexpr uint8_t MEAS_MED_PREC      = 0xF6;  ///< Medium-precision (5 ms)
    constexpr uint8_t MEAS_LOW_PREC      = 0xE0;  ///< Low-precision (2 ms)
    constexpr uint8_t HEATER_200MW_1S    = 0x39;  ///< Heater 200 mW, 1 s pulse
    constexpr uint8_t HEATER_200MW_100MS = 0x32;  ///< Heater 200 mW, 100 ms pulse
    constexpr uint8_t HEATER_110MW_1S    = 0x2F;  ///< Heater 110 mW, 1 s pulse
    constexpr uint8_t HEATER_110MW_100MS = 0x24;  ///< Heater 110 mW, 100 ms pulse
    constexpr uint8_t HEATER_20MW_1S     = 0x1E;  ///< Heater 20 mW, 1 s pulse
    constexpr uint8_t HEATER_20MW_100MS  = 0x15;  ///< Heater 20 mW, 100 ms pulse
    constexpr uint8_t SOFT_RESET         = 0x94;  ///< Software reset
    constexpr uint8_t READ_SERIAL        = 0x89;  ///< Read 32-bit serial number
}

// ---------------------------------------------------------------------------
// Data structures
// ---------------------------------------------------------------------------

/// SHT40 measurement result
struct SHT40_Measurement {
    float   temperature_c;    ///< Temperature in degrees Celsius
    float   humidity_pct;     ///< Relative humidity in percent
    bool    valid;             ///< true if CRC check passed
};

// ---------------------------------------------------------------------------
// Driver class
// ---------------------------------------------------------------------------

/**
 * @brief Driver class for SHT40 temperature/humidity sensor.
 *
 * Usage:
 * @code
 *   SHT40 sht;
 *   sht.begin(&Wire);
 *   SHT40_Measurement m = sht.measure();
 *   if (m.valid) Serial.println(m.temperature_c);
 * @endcode
 */
class SHT40 {
public:
    SHT40();

    /**
     * @brief Initialise SHT40 on the given I2C bus.
     *
     * Issues a soft reset and waits for device ready.
     *
     * @param wire      Pointer to Wire instance.
     * @param i2c_addr  7-bit I2C address (default 0x44).
     * @return true if sensor is present and responds.
     */
    bool begin(TwoWire *wire = &Wire,
               uint8_t i2c_addr = SHT40_I2C_ADDR);

    /**
     * @brief Perform a measurement using the configured command.
     *
     * Sends SHT40_MEAS_MODE command, waits for conversion, reads
     * 6-byte result, verifies CRC, and converts to physical units.
     *
     * @return Measurement result (check .valid before using values).
     */
    SHT40_Measurement measure(void);

    /**
     * @brief Perform a single temperature-only measurement (faster).
     * @return Temperature in °C, or NAN on error.
     */
    float measureTemperature(void);

    /**
     * @brief Issue a software reset to the sensor.
     * @return true on success.
     */
    bool softReset(void);

    /**
     * @brief Read the 32-bit serial number.
     * @param[out] serial  Filled with sensor serial number.
     * @return true on success.
     */
    bool readSerial(uint32_t &serial);

    /**
     * @brief Enter idle state (sensor powers down between measurements
     * automatically — no separate shutdown needed for SHT40).
     *
     * The SHT40 draws ~0.4 µA in standby; no explicit power-down command.
     * This function is a no-op but provided for API consistency.
     */
    void powerDown(void);

private:
    TwoWire *_wire;
    uint8_t  _addr;

    bool    sendCmd(uint8_t cmd);
    bool    readBytes(uint8_t *buf, uint8_t len);
    uint8_t crc8(const uint8_t *data, uint8_t len);
    static constexpr uint8_t CRC_POLYNOMIAL = 0x31;
    static constexpr uint8_t CRC_INIT       = 0xFF;
};
