/**
 * @file power_manager.cpp
 * @brief Power management implementation.
 *
 * Battery SoC model:
 *   A simple linear interpolation between BATT_EMPTY_MV (0%) and
 *   BATT_FULL_MV (100%).  For more accurate Li-ion SoC estimation, replace
 *   voltageToPercent() with a lookup table derived from discharge curve data.
 *
 * Voltage divider formula:
 *   V_batt = V_adc × (R1 + R2) / R2
 *   where V_adc = raw × VREF / (2^RESOLUTION - 1)
 */

#include "power_manager.h"
#include "../config/pins.h"

// ---------------------------------------------------------------------------
PowerManager::PowerManager()
    : _incl(nullptr)
    , _accel(nullptr)
    , _sht(nullptr)
{
    _batt = {0.0f, 0, false, false, false};
}

// ---------------------------------------------------------------------------
void PowerManager::begin(IIS2ICLX *incl, LIS2DW12 *accel, SHT40 *sht) {
    _incl  = incl;
    _accel = accel;
    _sht   = sht;

#if FEATURE_BATTERY_MONITORING
    if (PIN_VALID(PIN_BATT_ADC)) {
        pinMode(PIN_BATT_ADC, INPUT_ANALOG);
        analogReadResolution(BATT_ADC_RESOLUTION);
    }
#endif

    if (PIN_VALID(PIN_SENSOR_PWR_EN)) {
        pinMode(PIN_SENSOR_PWR_EN, OUTPUT);
        digitalWrite(PIN_SENSOR_PWR_EN, HIGH);  // Power on by default
    }
}

// ---------------------------------------------------------------------------
BatteryStatus PowerManager::measureBattery(void) {
#if FEATURE_BATTERY_MONITORING
    if (!PIN_VALID(PIN_BATT_ADC)) {
        _batt.valid = false;
        return _batt;
    }

    // Oversampled read
    uint32_t sum = 0;
    for (uint8_t i = 0; i < BATT_SAMPLES; i++) {
        sum += readADCRaw();
        delay(1);
    }
    uint16_t avg_raw = static_cast<uint16_t>(sum / BATT_SAMPLES);

    float v_adc_mv     = adcRawToVoltage(avg_raw);
    // Undo voltage divider: V_batt = V_adc × (R1+R2)/R2
    float v_batt_mv    = v_adc_mv * (static_cast<float>(BATT_DIVIDER_R1 + BATT_DIVIDER_R2) /
                                     static_cast<float>(BATT_DIVIDER_R2));

    _batt.voltage_mv   = v_batt_mv;
    _batt.percent      = voltageToPercent(v_batt_mv);
    _batt.low_battery  = (_batt.percent <= 10);
    _batt.critical     = (_batt.percent <= 3);
    _batt.valid        = true;
#else
    _batt.valid = false;
#endif
    return _batt;
}

// ---------------------------------------------------------------------------
BatteryStatus PowerManager::getBatteryStatus(void) const {
    return _batt;
}

// ---------------------------------------------------------------------------
void PowerManager::prepareForSleep(void) {
    // 1. Power down IIS2ICLX (stops sampling, ~3 µA)
    if (_incl) _incl->powerDown();

    // 2. SHT40 powers down automatically (no action needed)
    if (_sht)  _sht->powerDown();

    // 3. Disable I2C bus (releases SDA/SCL, turns off pull-up current path)
    Wire.end();

#if FEATURE_SERIAL_DEBUG
    // 4. Flush and disable debug UART
    DEBUG_SERIAL.flush();
    DEBUG_SERIAL.end();
#endif

    // 5. Cut sensor power rail if available
    if (PIN_VALID(PIN_SENSOR_PWR_EN)) {
        digitalWrite(PIN_SENSOR_PWR_EN, LOW);
    }

    // 6. Ensure LED is off
    if (PIN_VALID(PIN_STATUS_LED)) {
        digitalWrite(PIN_STATUS_LED, LOW);
    }

    // 7. Disable battery ADC pin pull (set to analog input)
#if FEATURE_BATTERY_MONITORING
    if (PIN_VALID(PIN_BATT_ADC)) {
        pinMode(PIN_BATT_ADC, INPUT_ANALOG);
    }
#endif
}

// ---------------------------------------------------------------------------
void PowerManager::resumeFromSleep(void) {
    // 1. Re-enable sensor power rail
    if (PIN_VALID(PIN_SENSOR_PWR_EN)) {
        digitalWrite(PIN_SENSOR_PWR_EN, HIGH);
        delay(SENSOR_WARMUP_MS);
    }

    // 2. Restart I2C
    Wire.begin();
    Wire.setClock(400000);  // 400 kHz fast mode

#if FEATURE_SERIAL_DEBUG
    // 3. Restart debug UART
    DEBUG_SERIAL.begin(DEBUG_BAUD_RATE);
#endif

    // 4. Wake sensors
    if (_incl)  _incl->powerUp();
    // LIS2DW12 stays active (needed for interrupt wake)
    // SHT40 wakes on first command
}

// ---------------------------------------------------------------------------
bool PowerManager::isCriticalBattery(void) const {
    return _batt.valid && _batt.critical;
}

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------
uint16_t PowerManager::readADCRaw(void) {
    if (!PIN_VALID(PIN_BATT_ADC)) return 0;
    return static_cast<uint16_t>(analogRead(PIN_BATT_ADC));
}

float PowerManager::adcRawToVoltage(uint16_t raw) {
    // V_adc (mV) = raw × VREF / (2^N - 1)
    constexpr float max_count = static_cast<float>((1 << BATT_ADC_RESOLUTION) - 1);
    return (static_cast<float>(raw) / max_count) * static_cast<float>(BATT_VREF_MV);
}

uint8_t PowerManager::voltageToPercent(float voltage_mv) {
    if (voltage_mv >= static_cast<float>(BATT_FULL_MV))  return 100;
    if (voltage_mv <= static_cast<float>(BATT_EMPTY_MV)) return 0;

    float range   = static_cast<float>(BATT_FULL_MV - BATT_EMPTY_MV);
    float shifted = voltage_mv - static_cast<float>(BATT_EMPTY_MV);
    return static_cast<uint8_t>((shifted / range) * 100.0f + 0.5f);
}
