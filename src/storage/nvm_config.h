/**
 * @file nvm_config.h
 * @brief Non-volatile configuration persistence via EEPROM emulation.
 *
 * STM32L432 does not have dedicated EEPROM but provides 64 kB Flash for
 * data storage through the HAL_FLASHEx_DATAEEPROM_* API, or via the
 * Arduino EEPROM library emulation layer provided by the STM32duino core.
 *
 * This module:
 *   - Saves a raw byte buffer to the emulated EEPROM address space.
 *   - Loads and validates a previously saved buffer (magic number + version).
 *   - Performs wear-levelling by only writing bytes that changed.
 *
 * Maximum stored payload: sizeof(RuntimeConfig) ≈ 80 bytes (well within
 * the 4096-byte EEPROM emulation space on STM32L432).
 *
 * Usage:
 * @code
 *   // Load on boot:
 *   RuntimeConfig cfg;
 *   if (!nvm_load(reinterpret_cast<uint8_t*>(&cfg), sizeof(cfg))) {
 *       config_set_defaults(&cfg);
 *   }
 *
 *   // Save after OTA update:
 *   nvm_save(reinterpret_cast<const uint8_t*>(&cfg), sizeof(cfg));
 * @endcode
 */

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "../config/config.h"

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------

/**
 * @brief Save @p len bytes from @p data to EEPROM at NVM_BASE_ADDRESS.
 *
 * Prepends an 8-byte header containing magic number and data length.
 * Only bytes that differ from the current EEPROM content are written
 * to minimise Flash wear.
 *
 * @param data  Pointer to data to save.
 * @param len   Number of bytes to save (max 512).
 * @return true on success.
 */
bool nvm_save(const uint8_t *data, uint16_t len);

/**
 * @brief Load @p len bytes from EEPROM at NVM_BASE_ADDRESS into @p data.
 *
 * Verifies the magic number and data length header before copying.
 * If the header is invalid (first-use / version change), returns false
 * and @p data is not modified.
 *
 * @param data  Output buffer to receive loaded data.
 * @param len   Expected number of bytes (must match saved length).
 * @return true if data was valid and loaded successfully.
 */
bool nvm_load(uint8_t *data, uint16_t len);

/**
 * @brief Erase (invalidate) the stored configuration.
 *
 * Overwrites the magic number so the next boot treats it as first-use.
 * @return true on success.
 */
bool nvm_erase(void);

/**
 * @brief Return true if a valid configuration blob is stored.
 */
bool nvm_has_valid_config(uint16_t expected_len);
