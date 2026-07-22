/**
 * @file nvm_config.cpp
 * @brief NVM configuration persistence using EEPROM emulation.
 *
 * Layout in emulated EEPROM:
 *
 *  Offset 0  : [4 bytes] Magic number (NVM_MAGIC_NUMBER)
 *  Offset 4  : [2 bytes] Data length (uint16_t)
 *  Offset 6  : [1 byte]  Config version (NVM_CONFIG_VERSION)
 *  Offset 7  : [1 byte]  Simple XOR checksum of data bytes
 *  Offset 8  : [N bytes] Raw config data blob
 *
 * Total header: 8 bytes.
 */

#include "nvm_config.h"
#include <EEPROM.h>   // Provided by STM32duino Arduino core (emulated EEPROM)
#include <string.h>

#define HEADER_SIZE    8u
#define MAGIC_OFFSET   0u
#define LEN_OFFSET     4u
#define VER_OFFSET     6u
#define CRC_OFFSET     7u
#define DATA_OFFSET    HEADER_SIZE

// ---------------------------------------------------------------------------
static uint8_t xor_checksum(const uint8_t *data, uint16_t len) {
    uint8_t cs = 0;
    for (uint16_t i = 0; i < len; i++) cs ^= data[i];
    return cs;
}

// ---------------------------------------------------------------------------
bool nvm_save(const uint8_t *data, uint16_t len) {
    if (!data || len == 0 || len > 512) return false;

#if FEATURE_NVM_CONFIG
    // Write magic number (4 bytes)
    uint32_t magic = NVM_MAGIC_NUMBER;
    for (uint8_t i = 0; i < 4; i++) {
        EEPROM.update(NVM_BASE_ADDRESS + MAGIC_OFFSET + i,
                      static_cast<uint8_t>(magic >> (i * 8)));
    }

    // Write length (2 bytes, little-endian)
    EEPROM.update(NVM_BASE_ADDRESS + LEN_OFFSET,     static_cast<uint8_t>(len & 0xFF));
    EEPROM.update(NVM_BASE_ADDRESS + LEN_OFFSET + 1, static_cast<uint8_t>(len >> 8));

    // Write version
    EEPROM.update(NVM_BASE_ADDRESS + VER_OFFSET, static_cast<uint8_t>(NVM_CONFIG_VERSION));

    // Write checksum
    EEPROM.update(NVM_BASE_ADDRESS + CRC_OFFSET, xor_checksum(data, len));

    // Write data
    for (uint16_t i = 0; i < len; i++) {
        EEPROM.update(NVM_BASE_ADDRESS + DATA_OFFSET + i, data[i]);
    }

    return true;
#else
    (void)data; (void)len;
    return false;
#endif
}

// ---------------------------------------------------------------------------
bool nvm_load(uint8_t *data, uint16_t len) {
    if (!data || len == 0) return false;

#if FEATURE_NVM_CONFIG
    // Read and verify magic
    uint32_t magic = 0;
    for (uint8_t i = 0; i < 4; i++) {
        magic |= (static_cast<uint32_t>(EEPROM.read(NVM_BASE_ADDRESS + MAGIC_OFFSET + i))
                  << (i * 8));
    }
    if (magic != NVM_MAGIC_NUMBER) return false;

    // Read and verify stored length
    uint16_t stored_len =
        static_cast<uint16_t>(EEPROM.read(NVM_BASE_ADDRESS + LEN_OFFSET)) |
        (static_cast<uint16_t>(EEPROM.read(NVM_BASE_ADDRESS + LEN_OFFSET + 1)) << 8);
    if (stored_len != len) return false;

    // Read and verify version
    uint8_t ver = EEPROM.read(NVM_BASE_ADDRESS + VER_OFFSET);
    if (ver != NVM_CONFIG_VERSION) return false;

    // Read data
    for (uint16_t i = 0; i < len; i++) {
        data[i] = EEPROM.read(NVM_BASE_ADDRESS + DATA_OFFSET + i);
    }

    // Verify checksum
    uint8_t stored_cs = EEPROM.read(NVM_BASE_ADDRESS + CRC_OFFSET);
    if (stored_cs != xor_checksum(data, len)) return false;

    return true;
#else
    (void)data; (void)len;
    return false;
#endif
}

// ---------------------------------------------------------------------------
bool nvm_erase(void) {
#if FEATURE_NVM_CONFIG
    // Overwrite magic with 0x00000000 to invalidate
    for (uint8_t i = 0; i < 4; i++) {
        EEPROM.update(NVM_BASE_ADDRESS + MAGIC_OFFSET + i, 0x00);
    }
    return true;
#else
    return false;
#endif
}

// ---------------------------------------------------------------------------
bool nvm_has_valid_config(uint16_t expected_len) {
    uint8_t dummy;
    // We re-use nvm_load to validate; need a temp buffer
    // Simpler: just check magic and length without reading data
#if FEATURE_NVM_CONFIG
    uint32_t magic = 0;
    for (uint8_t i = 0; i < 4; i++) {
        magic |= (static_cast<uint32_t>(EEPROM.read(NVM_BASE_ADDRESS + MAGIC_OFFSET + i))
                  << (i * 8));
    }
    if (magic != NVM_MAGIC_NUMBER) return false;

    uint16_t stored_len =
        static_cast<uint16_t>(EEPROM.read(NVM_BASE_ADDRESS + LEN_OFFSET)) |
        (static_cast<uint16_t>(EEPROM.read(NVM_BASE_ADDRESS + LEN_OFFSET + 1)) << 8);
    return (stored_len == expected_len);
#else
    (void)expected_len; (void)dummy;
    return false;
#endif
}
