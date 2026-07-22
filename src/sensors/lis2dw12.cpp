/**
 * @file lis2dw12.cpp
 * @brief LIS2DW12 accelerometer driver implementation.
 *
 * Full-scale sensitivity (14-bit data, left-aligned in 16-bit output):
 *   ±2 g  → 0.244 mg/LSB  (raw >> 2 then × 0.244 mg)
 *   ±4 g  → 0.488 mg/LSB
 *   ±8 g  → 0.976 mg/LSB
 *   ±16 g → 1.952 mg/LSB
 *
 * The LIS2DW12 outputs 14-bit data left-aligned in 16-bit registers.
 * Dividing raw by 4 (right-shift 2) gives 14-bit signed value, then
 * multiply by sensitivity.
 */

#include "lis2dw12.h"
#include <math.h>

#define LIS2DW12_WHO_AM_I_VAL  0x44

// CTRL1 ODR bits [7:4]
#define CTRL1_ODR_POWERDOWN  0x00
#define CTRL1_ODR_12_5HZ     0x20   ///< LP mode 12.5 Hz
#define CTRL1_ODR_25HZ       0x30
#define CTRL1_ODR_50HZ       0x40
#define CTRL1_ODR_100HZ      0x50
// CTRL1 Mode bits [3:2] — LP mode 1
#define CTRL1_MODE_LP1       0x00   ///< Low-power mode 1 (12-bit)
#define CTRL1_MODE_LP2       0x04
#define CTRL1_LP_EN          0x00   ///< LP bit (bit 1 = 0 for LP)

// CTRL6 FS bits [5:4]
#define CTRL6_FS_2G          0x00
#define CTRL6_FS_4G          0x10
#define CTRL6_FS_8G          0x20
#define CTRL6_FS_16G         0x30

// Sensitivity in g/LSB (14-bit data, i.e. raw >> 2)
#define SENS_2G   (0.000244f)
#define SENS_4G   (0.000488f)
#define SENS_8G   (0.000976f)
#define SENS_16G  (0.001952f)

// ---------------------------------------------------------------------------
LIS2DW12::LIS2DW12()
    : _wire(nullptr)
    , _addr(LIS2DW12_I2C_ADDR)
    , _sensitivity(SENS_4G)
    , _ctrl1_shadow(0)
{}

// ---------------------------------------------------------------------------
bool LIS2DW12::begin(TwoWire *wire, uint8_t i2c_addr) {
    _wire = wire;
    _addr = i2c_addr;

    if (whoAmI() != LIS2DW12_WHO_AM_I_VAL) return false;
    return configure();
}

// ---------------------------------------------------------------------------
bool LIS2DW12::configure(void) {
    // Software reset
    writeReg(LIS2DW12_REG::CTRL2, 0x44);  // BOOT=1, SOFT_RESET=1
    delay(10);

    // BDU=1, IF_ADD_INC=1
    if (!writeReg(LIS2DW12_REG::CTRL2, 0x08)) return false;

    // Select ODR bits
    uint8_t odr_bits;
#if   LIS2DW12_ODR_HZ <= 12
    odr_bits = CTRL1_ODR_12_5HZ;
#elif LIS2DW12_ODR_HZ <= 25
    odr_bits = CTRL1_ODR_25HZ;
#elif LIS2DW12_ODR_HZ <= 50
    odr_bits = CTRL1_ODR_50HZ;
#else
    odr_bits = CTRL1_ODR_100HZ;
#endif

    // LP mode 1, configured ODR
    _ctrl1_shadow = static_cast<uint8_t>(odr_bits | CTRL1_MODE_LP1);
    if (!writeReg(LIS2DW12_REG::CTRL1, _ctrl1_shadow)) return false;

    // Select FS bits and sensitivity
    uint8_t fs_bits;
#if   LIS2DW12_FS_G <= 2
    fs_bits      = CTRL6_FS_2G;
    _sensitivity = SENS_2G;
#elif LIS2DW12_FS_G <= 4
    fs_bits      = CTRL6_FS_4G;
    _sensitivity = SENS_4G;
#elif LIS2DW12_FS_G <= 8
    fs_bits      = CTRL6_FS_8G;
    _sensitivity = SENS_8G;
#else
    fs_bits      = CTRL6_FS_16G;
    _sensitivity = SENS_16G;
#endif

    // Low-noise enabled, BW = ODR/2
    if (!writeReg(LIS2DW12_REG::CTRL6, static_cast<uint8_t>(fs_bits | 0x04))) return false;

    return true;
}

// ---------------------------------------------------------------------------
bool LIS2DW12::configureWakeInterrupt(void) {
    // Compute threshold register value:
    // WAKE_UP_THS[5:0] = threshold_mg / (FS_g * 1000 / 64)
    // For FS=±4g: step = 4000/64 = 62.5 mg per LSB
    float step_mg = (static_cast<float>(LIS2DW12_FS_G) * 1000.0f) / 64.0f;
    uint8_t ths   = static_cast<uint8_t>(
                        constrain(LIS2DW12_WAKE_THRESHOLD_MG / step_mg, 1, 63));

    // Duration
    uint8_t dur   = static_cast<uint8_t>(
                        constrain(LIS2DW12_WAKE_DURATION_CYCLES, 0, 3));

    // WAKE_UP_THS: [7] = single-tap, [6] = sleep/wake, [5:0] = threshold
    if (!writeReg(LIS2DW12_REG::WAKE_UP_THS, ths)) return false;

    // WAKE_UP_DUR: [7:6] = FF_DUR MSB, [5:4] = WAKE_DUR, [3] = STATIONARY, [2:0] = SLEEP_DUR
    if (!writeReg(LIS2DW12_REG::WAKE_UP_DUR,
                  static_cast<uint8_t>((dur & 0x03) << 4))) return false;

    // Route WAKE_UP to INT1 (CTRL4_INT1 bit 5)
    if (!writeReg(LIS2DW12_REG::CTRL4_INT1, 0x20)) return false;

    // CTRL3: INT active-high (bit 3 = 0), push-pull
    if (!writeReg(LIS2DW12_REG::CTRL3, 0x00)) return false;

    // Enable interrupts via CTRL7 (bit 5 = INTERRUPTS_ENABLE)
    uint8_t ctrl7 = readReg(LIS2DW12_REG::CTRL7);
    ctrl7 |= 0x20;
    if (!writeReg(LIS2DW12_REG::CTRL7, ctrl7)) return false;

    return true;
}

// ---------------------------------------------------------------------------
bool LIS2DW12::readWakeEvent(LIS2DW12_WakeEvent &evt) {
    uint8_t src = readReg(LIS2DW12_REG::WAKE_UP_SRC);
    evt.raw_src   = src;
    evt.wake_x    = (src & 0x01) != 0;
    evt.wake_y    = (src & 0x02) != 0;
    evt.wake_z    = (src & 0x04) != 0;
    evt.free_fall = (src & 0x08) != 0;

    // Read peak accel if wake event present
    bool is_event = (src & 0x08) != 0 || (src & 0x07) != 0;
    evt.peak_accel_g = 0.0f;
    if (is_event) {
        LIS2DW12_AccelSample s;
        if (readAccel(s)) {
            float mag = sqrtf(s.x_g * s.x_g + s.y_g * s.y_g + s.z_g * s.z_g);
            evt.peak_accel_g = mag;
        }
    }
    return is_event;
}

// ---------------------------------------------------------------------------
bool LIS2DW12::readAccel(LIS2DW12_AccelSample &sample) {
    uint8_t buf[6];
    if (!readBurst(LIS2DW12_REG::OUT_X_L, buf, 6)) {
        sample.valid = false;
        return false;
    }
    // 16-bit left-aligned 14-bit data → right-shift 2 to get signed 14-bit
    int16_t rawx = static_cast<int16_t>((static_cast<uint16_t>(buf[1]) << 8) | buf[0]);
    int16_t rawy = static_cast<int16_t>((static_cast<uint16_t>(buf[3]) << 8) | buf[2]);
    int16_t rawz = static_cast<int16_t>((static_cast<uint16_t>(buf[5]) << 8) | buf[4]);

    sample.x_g   = rawToG(rawx);
    sample.y_g   = rawToG(rawy);
    sample.z_g   = rawToG(rawz);
    sample.valid = true;
    return true;
}

// ---------------------------------------------------------------------------
uint16_t LIS2DW12::burstCapture(LIS2DW12_AccelSample *buf, uint16_t count) {
    uint16_t n = 0;
    for (; n < count; ++n) {
        if (!readAccel(buf[n])) break;
        delay(static_cast<unsigned long>(1000 / LIS2DW12_ODR_HZ));
    }
    return n;
}

// ---------------------------------------------------------------------------
void LIS2DW12::powerDown(void) {
    writeReg(LIS2DW12_REG::CTRL1, CTRL1_ODR_POWERDOWN);
}

// ---------------------------------------------------------------------------
void LIS2DW12::powerUp(void) {
    writeReg(LIS2DW12_REG::CTRL1, _ctrl1_shadow);
    delay(5);
    configureWakeInterrupt();
}

// ---------------------------------------------------------------------------
bool LIS2DW12::reset(void) {
    writeReg(LIS2DW12_REG::CTRL2, 0x44);
    delay(10);
    return configure();
}

// ---------------------------------------------------------------------------
uint8_t LIS2DW12::whoAmI(void) {
    return readReg(LIS2DW12_REG::WHO_AM_I);
}

// ---------------------------------------------------------------------------
float LIS2DW12::rawToG(int16_t raw) const {
    // 14-bit data left-aligned → right-shift 2
    int16_t val14 = raw >> 2;
    return static_cast<float>(val14) * _sensitivity;
}

// ---------------------------------------------------------------------------
// Private I2C helpers
// ---------------------------------------------------------------------------
uint8_t LIS2DW12::readReg(uint8_t reg) {
    _wire->beginTransmission(_addr);
    _wire->write(reg);
    if (_wire->endTransmission(false) != 0) return 0xFF;
    if (_wire->requestFrom(_addr, static_cast<uint8_t>(1)) != 1) return 0xFF;
    return static_cast<uint8_t>(_wire->read());
}

bool LIS2DW12::writeReg(uint8_t reg, uint8_t val) {
    _wire->beginTransmission(_addr);
    _wire->write(reg);
    _wire->write(val);
    return (_wire->endTransmission() == 0);
}

bool LIS2DW12::readBurst(uint8_t reg, uint8_t *buf, uint8_t len) {
    _wire->beginTransmission(_addr);
    _wire->write(reg);
    if (_wire->endTransmission(false) != 0) return false;
    if (_wire->requestFrom(_addr, len) != len) return false;
    for (uint8_t i = 0; i < len; i++) {
        buf[i] = static_cast<uint8_t>(_wire->read());
    }
    return true;
}
