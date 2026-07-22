/**
 * @file sht40.cpp
 * @brief SHT40 temperature / humidity sensor driver implementation.
 *
 * CRC-8 polynomial: 0x31 (x^8 + x^5 + x^4 + 1), init value 0xFF.
 * Conversion formulae from SHT4x datasheet §4.6:
 *   T(°C)  = -45 + 175 × (raw_T / 65535)
 *   RH(%)  = -6  + 125 × (raw_RH / 65535)  (clamped 0–100%)
 */

#include "sht40.h"
#include <math.h>

// Measurement durations (ms) per command
#define MEAS_DELAY_HIGH_MS  10
#define MEAS_DELAY_MED_MS    5
#define MEAS_DELAY_LOW_MS    2
#define RESET_DELAY_MS       2

// ---------------------------------------------------------------------------
SHT40::SHT40()
    : _wire(nullptr)
    , _addr(SHT40_I2C_ADDR)
{}

// ---------------------------------------------------------------------------
bool SHT40::begin(TwoWire *wire, uint8_t i2c_addr) {
    _wire = wire;
    _addr = i2c_addr;

    // Issue soft reset to put device in known state
    if (!softReset()) return false;

    // Try a measurement to verify communication
    SHT40_Measurement m = measure();
    return m.valid;
}

// ---------------------------------------------------------------------------
SHT40_Measurement SHT40::measure(void) {
    SHT40_Measurement result = {0.0f, 0.0f, false};

    uint8_t cmd = SHT40_MEAS_MODE;
    uint16_t delay_ms;

    switch (cmd) {
        case SHT40_CMD::MEAS_MED_PREC: delay_ms = MEAS_DELAY_MED_MS; break;
        case SHT40_CMD::MEAS_LOW_PREC: delay_ms = MEAS_DELAY_LOW_MS; break;
        default:                        delay_ms = MEAS_DELAY_HIGH_MS; break;
    }

    if (!sendCmd(cmd)) return result;
    delay(delay_ms);

    uint8_t buf[6];
    if (!readBytes(buf, 6)) return result;

    // Verify CRCs: bytes 0-1 (temp) with CRC at byte 2;
    //               bytes 3-4 (rh) with CRC at byte 5
    if (crc8(buf + 0, 2) != buf[2]) return result;
    if (crc8(buf + 3, 2) != buf[5]) return result;

    uint16_t raw_t  = static_cast<uint16_t>((static_cast<uint16_t>(buf[0]) << 8) | buf[1]);
    uint16_t raw_rh = static_cast<uint16_t>((static_cast<uint16_t>(buf[3]) << 8) | buf[4]);

    result.temperature_c = -45.0f + 175.0f * (static_cast<float>(raw_t) / 65535.0f);
    result.humidity_pct  = -6.0f  + 125.0f * (static_cast<float>(raw_rh) / 65535.0f);

    // Clamp humidity to valid range
    if (result.humidity_pct < 0.0f)   result.humidity_pct = 0.0f;
    if (result.humidity_pct > 100.0f) result.humidity_pct = 100.0f;

    result.valid = true;
    return result;
}

// ---------------------------------------------------------------------------
float SHT40::measureTemperature(void) {
    SHT40_Measurement m = measure();
    return m.valid ? m.temperature_c : NAN;
}

// ---------------------------------------------------------------------------
bool SHT40::softReset(void) {
    if (!sendCmd(SHT40_CMD::SOFT_RESET)) return false;
    delay(RESET_DELAY_MS);
    return true;
}

// ---------------------------------------------------------------------------
bool SHT40::readSerial(uint32_t &serial) {
    if (!sendCmd(SHT40_CMD::READ_SERIAL)) return false;
    delay(1);

    uint8_t buf[6];
    if (!readBytes(buf, 6)) return false;

    if (crc8(buf + 0, 2) != buf[2]) return false;
    if (crc8(buf + 3, 2) != buf[5]) return false;

    serial = (static_cast<uint32_t>(buf[0]) << 24) |
             (static_cast<uint32_t>(buf[1]) << 16) |
             (static_cast<uint32_t>(buf[3]) << 8)  |
              static_cast<uint32_t>(buf[4]);
    return true;
}

// ---------------------------------------------------------------------------
void SHT40::powerDown(void) {
    // SHT40 self-powers down between measurements; no action needed
}

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------
bool SHT40::sendCmd(uint8_t cmd) {
    _wire->beginTransmission(_addr);
    _wire->write(cmd);
    return (_wire->endTransmission() == 0);
}

bool SHT40::readBytes(uint8_t *buf, uint8_t len) {
    if (_wire->requestFrom(_addr, len) != len) return false;
    for (uint8_t i = 0; i < len; i++) {
        buf[i] = static_cast<uint8_t>(_wire->read());
    }
    return true;
}

uint8_t SHT40::crc8(const uint8_t *data, uint8_t len) {
    uint8_t crc = CRC_INIT;
    for (uint8_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; bit++) {
            if (crc & 0x80) {
                crc = static_cast<uint8_t>((crc << 1) ^ CRC_POLYNOMIAL);
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}
