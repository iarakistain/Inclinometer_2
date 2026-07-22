/**
 * @file iis2iclx.cpp
 * @brief IIS2ICLX inclinometer driver implementation.
 *
 * Full-scale sensitivity values (§4.5 of DS12127):
 *   ±0.5 g → 0.015 mg/LSB  (61 µg/LSB)
 *   ±1.0 g → 0.030 mg/LSB
 *   ±2.0 g → 0.061 mg/LSB
 *   ±3.0 g → 0.122 mg/LSB  (not standard; use next)
 *
 * Note: IIS2ICLX is a dual-axis (X+Y) MEMS inclinometer — it does NOT have
 * a Z output register. The inclination angle is computed from sin⁻¹(ax/g) or
 * sin⁻¹(ay/g) depending on the mounting orientation.
 */

#include "iis2iclx.h"
#include <math.h>

// WHO_AM_I expected value
#define IIS2ICLX_WHO_AM_I_VAL  0x6B

// CTRL1_XL ODR bits [7:4]
#define ODR_BITS_12_5HZ   0x10
#define ODR_BITS_26HZ     0x20
#define ODR_BITS_52HZ     0x30
#define ODR_BITS_104HZ    0x40
#define ODR_BITS_208HZ    0x50

// CTRL1_XL FS bits [3:2]
#define FS_BITS_05G       0x00   // ±0.5 g  (IIS2ICLX unique range)
#define FS_BITS_1G        0x04   // ±1 g   (Note: chip encodes differently – see DS)
#define FS_BITS_2G        0x08   // ±2 g
#define FS_BITS_3G        0x0C   // ±3 g

// Sensitivity in g/LSB (16-bit signed output, 2's complement)
#define SENSITIVITY_05G   (0.000061f)   ///< 0.061 mg/LSB = 61 µg/LSB for ±0.5 g
#define SENSITIVITY_1G    (0.000122f)
#define SENSITIVITY_2G    (0.000244f)

// Temperature: 256 LSB/°C, offset 0 at 25 °C
#define TEMP_SENS         (1.0f / 256.0f)
#define TEMP_OFFSET_C     25.0f

// ---------------------------------------------------------------------------
IIS2ICLX::IIS2ICLX()
    : _wire(nullptr)
    , _addr(IIS2ICLX_I2C_ADDR)
    , _sensitivity(SENSITIVITY_2G)
    , _ctrl1_shadow(0)
{}

// ---------------------------------------------------------------------------
bool IIS2ICLX::begin(TwoWire *wire, uint8_t i2c_addr) {
    _wire = wire;
    _addr = i2c_addr;

    if (whoAmI() != IIS2ICLX_WHO_AM_I_VAL) {
        return false;
    }
    return configure();
}

// ---------------------------------------------------------------------------
bool IIS2ICLX::configure(void) {
    // Software reset
    if (!writeReg(IIS2ICLX_REG::CTRL3_C, 0x01)) return false;
    delay(10);

    // Block data update (BDU=1) + auto-increment (IF_INC=1)
    if (!writeReg(IIS2ICLX_REG::CTRL3_C, 0x44)) return false;

    // Determine ODR bits
    uint8_t odr_bits;
#if   IIS2ICLX_ODR_HZ <= 12
    odr_bits = ODR_BITS_12_5HZ;
#elif IIS2ICLX_ODR_HZ <= 26
    odr_bits = ODR_BITS_26HZ;
#elif IIS2ICLX_ODR_HZ <= 52
    odr_bits = ODR_BITS_52HZ;
#else
    odr_bits = ODR_BITS_104HZ;
#endif

    // Determine FS bits and sensitivity
    uint8_t fs_bits;
#if IIS2ICLX_FS_G <= 1
    fs_bits      = FS_BITS_05G;
    _sensitivity = SENSITIVITY_05G;
#elif IIS2ICLX_FS_G <= 2
    fs_bits      = FS_BITS_2G;
    _sensitivity = SENSITIVITY_2G;
#else
    fs_bits      = FS_BITS_2G;
    _sensitivity = SENSITIVITY_2G;
#endif

    _ctrl1_shadow = static_cast<uint8_t>(odr_bits | fs_bits);
    if (!writeReg(IIS2ICLX_REG::CTRL1_XL, _ctrl1_shadow)) return false;

    // High-performance mode for XL (CTRL6_C HM_MODE = 0)
    if (!writeReg(IIS2ICLX_REG::CTRL6_C, 0x00)) return false;

    return true;
}

// ---------------------------------------------------------------------------
bool IIS2ICLX::dataReady(void) {
    uint8_t status = readReg(IIS2ICLX_REG::STATUS_REG);
    return (status & 0x01) != 0;   // XLDA bit
}

// ---------------------------------------------------------------------------
bool IIS2ICLX::readRaw(IIS2ICLX_RawSample &sample) {
    // Wait for XLDA
    uint32_t timeout = millis() + 200;
    while (!dataReady()) {
        if (millis() > timeout) return false;
        delay(1);
    }

    uint8_t buf[6];
    if (!readBurst(IIS2ICLX_REG::OUTX_L_XL, buf, 6)) return false;

    sample.x = static_cast<int16_t>(static_cast<uint16_t>(buf[1]) << 8 | buf[0]);
    sample.y = static_cast<int16_t>(static_cast<uint16_t>(buf[3]) << 8 | buf[2]);

    // Temperature (separate 2-byte read)
    uint8_t tbuf[2];
    if (readBurst(IIS2ICLX_REG::OUT_TEMP_L, tbuf, 2)) {
        sample.temp = static_cast<int16_t>(static_cast<uint16_t>(tbuf[1]) << 8 | tbuf[0]);
    } else {
        sample.temp = 0;
    }
    return true;
}

// ---------------------------------------------------------------------------
uint16_t IIS2ICLX::burstSample(IIS2ICLX_RawSample *buf, uint16_t count) {
    uint16_t n = 0;
    for (; n < count; ++n) {
        if (!readRaw(buf[n])) break;
    }
    return n;
}

// ---------------------------------------------------------------------------
IIS2ICLX_TiltResult IIS2ICLX::computeTilt(const IIS2ICLX_RawSample *buf,
                                           uint16_t count) {
    IIS2ICLX_TiltResult result = {};
    if (count == 0) {
        result.valid = false;
        return result;
    }

    // Accumulate
    int32_t sum_x = 0, sum_y = 0, sum_t = 0;
    for (uint16_t i = 0; i < count; i++) {
        sum_x += buf[i].x;
        sum_y += buf[i].y;
        sum_t += buf[i].temp;
    }

    float avg_x = static_cast<float>(sum_x) / static_cast<float>(count);
    float avg_y = static_cast<float>(sum_y) / static_cast<float>(count);
    float avg_t = static_cast<float>(sum_t) / static_cast<float>(count);

    result.accel_x_g  = avg_x * _sensitivity;
    result.accel_y_g  = avg_y * _sensitivity;
    result.chip_temp_c = rawToTemp(static_cast<int16_t>(avg_t));

    // Clamp to ±1 g before arcsin to prevent NaN on noise
    float ax = result.accel_x_g;
    float ay = result.accel_y_g;
    if (ax >  1.0f) ax =  1.0f;
    if (ax < -1.0f) ax = -1.0f;
    if (ay >  1.0f) ay =  1.0f;
    if (ay < -1.0f) ay = -1.0f;

    result.tilt_x_deg = asinf(ax) * (180.0f / M_PI);
    result.tilt_y_deg = asinf(ay) * (180.0f / M_PI);
    result.valid      = true;
    return result;
}

// ---------------------------------------------------------------------------
IIS2ICLX_TiltResult IIS2ICLX::measureTilt(void) {
    IIS2ICLX_RawSample samples[IIS2ICLX_SAMPLES];
    uint16_t n = burstSample(samples, IIS2ICLX_SAMPLES);
    return computeTilt(samples, n);
}

// ---------------------------------------------------------------------------
float IIS2ICLX::rawToG(int16_t raw) const {
    return static_cast<float>(raw) * _sensitivity;
}

// ---------------------------------------------------------------------------
float IIS2ICLX::rawToTemp(int16_t raw) const {
    return static_cast<float>(raw) * TEMP_SENS + TEMP_OFFSET_C;
}

// ---------------------------------------------------------------------------
bool IIS2ICLX::reset(void) {
    writeReg(IIS2ICLX_REG::CTRL3_C, 0x01);
    delay(10);
    return configure();
}

// ---------------------------------------------------------------------------
void IIS2ICLX::powerDown(void) {
    // Set ODR = 0 (power-down mode)
    writeReg(IIS2ICLX_REG::CTRL1_XL, 0x00);
}

// ---------------------------------------------------------------------------
void IIS2ICLX::powerUp(void) {
    writeReg(IIS2ICLX_REG::CTRL1_XL, _ctrl1_shadow);
    delay(static_cast<unsigned long>(1000 / IIS2ICLX_ODR_HZ) + 5);
}

// ---------------------------------------------------------------------------
uint8_t IIS2ICLX::whoAmI(void) {
    return readReg(IIS2ICLX_REG::WHO_AM_I);
}

// ---------------------------------------------------------------------------
// Private I2C helpers
// ---------------------------------------------------------------------------
uint8_t IIS2ICLX::readReg(uint8_t reg) {
    _wire->beginTransmission(_addr);
    _wire->write(reg);
    if (_wire->endTransmission(false) != 0) return 0xFF;
    if (_wire->requestFrom(_addr, static_cast<uint8_t>(1)) != 1) return 0xFF;
    return static_cast<uint8_t>(_wire->read());
}

bool IIS2ICLX::writeReg(uint8_t reg, uint8_t val) {
    _wire->beginTransmission(_addr);
    _wire->write(reg);
    _wire->write(val);
    return (_wire->endTransmission() == 0);
}

bool IIS2ICLX::readBurst(uint8_t reg, uint8_t *buf, uint8_t len) {
    _wire->beginTransmission(_addr);
    _wire->write(reg);
    if (_wire->endTransmission(false) != 0) return false;
    if (_wire->requestFrom(_addr, len) != len) return false;
    for (uint8_t i = 0; i < len; i++) {
        buf[i] = static_cast<uint8_t>(_wire->read());
    }
    return true;
}
