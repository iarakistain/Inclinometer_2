/**
 * @file notecard_transport.h
 * @brief Blues Wireless Notecard transport layer (I2C and Serial).
 *
 * This module wraps the Notecard note-c library / Notecard Arduino library
 * to provide:
 *   - Initialisation (hub.set, card.version)
 *   - Sending outbound notes (note.add)
 *   - Receiving inbound notes (note.get)
 *   - Connection status / sync management
 *
 * Transport selection at compile time:
 *   FEATURE_NOTECARD_I2C == 1  →  I2C via Wire (default, lower power)
 *   FEATURE_NOTECARD_I2C == 0  →  Serial1 at NOTECARD_BAUD_RATE
 *
 * The Notecard note-c library (https://github.com/blues/note-c) must be
 * present as a library dependency.  It is abstracted here so that the rest
 * of the firmware is independent of the note-c API surface.
 *
 * note-c board support note:
 *   The note-c library requires platform hooks registered via NoteSetFn*
 *   (or NoteInitI2C / NoteInitSerial).  Call notecard_init() once before
 *   any other function in this module.
 */

#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <stdbool.h>
#include "../config/config.h"

// ---------------------------------------------------------------------------
// Notecard note-c forward declaration (avoid pulling full header here)
// ---------------------------------------------------------------------------
// The actual inclusion of note.h / Notecard.h occurs in the .cpp file.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Return codes
// ---------------------------------------------------------------------------

typedef enum {
    NOTECARD_OK          = 0,
    NOTECARD_ERR_TIMEOUT = 1,
    NOTECARD_ERR_IO      = 2,
    NOTECARD_ERR_PARSE   = 3,
    NOTECARD_ERR_BUSY    = 4,
    NOTECARD_ERR_NOCONN  = 5,
} NotecardStatus_t;

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------

/**
 * @brief Initialise Notecard transport and configure hub connection.
 *
 * Must be called once during setup().  Establishes I2C or Serial transport,
 * configures the product UID, and requests a minimal sync interval.
 *
 * @return NOTECARD_OK on success.
 */
NotecardStatus_t notecard_init(void);

/**
 * @brief Send a pre-built JSON body as an outbound note.
 *
 * Calls note.add with the given note file name and JSON body.
 * The Notecard queues the note for transmission on the next sync.
 *
 * @param note_file  Notecard note file name (e.g. "status.qo").
 * @param json_body  Null-terminated JSON object string (without outer braces
 *                   or note.add wrapping — this function adds the envelope).
 * @param sync_now   If true, request an immediate Notehub sync after adding.
 * @return           NOTECARD_OK on success.
 */
NotecardStatus_t notecard_send_note(const char *note_file,
                                    const char *json_body,
                                    bool        sync_now);

/**
 * @brief Retrieve the next available inbound note from a given file.
 *
 * Calls note.get for the specified note file.  On success, copies the
 * body JSON into @p out_buf.
 *
 * @param note_file   Notecard note file name (e.g. "config.qi").
 * @param out_buf     Buffer to receive body JSON string.
 * @param out_buf_len Size of out_buf.
 * @param[out] found  Set to true if a note was available.
 * @return            NOTECARD_OK, or error code.
 */
NotecardStatus_t notecard_recv_note(const char *note_file,
                                    char       *out_buf,
                                    uint16_t    out_buf_len,
                                    bool       &found);

/**
 * @brief Request an immediate sync with Notehub (hub.sync).
 *
 * Blocks until sync completes or NOTECARD_SYNC_TIMEOUT_MS elapses.
 *
 * @return NOTECARD_OK on success, NOTECARD_ERR_TIMEOUT if sync did not
 *         complete within the timeout.
 */
NotecardStatus_t notecard_sync(void);

/**
 * @brief Query Notecard connectivity and last sync status.
 *
 * @param[out] connected   true if Notecard has a live cellular connection.
 * @param[out] synced      true if the most recent sync completed successfully.
 * @return                 NOTECARD_OK, or error code.
 */
NotecardStatus_t notecard_get_status(bool &connected, bool &synced);

/**
 * @brief Put Notecard into its lowest-power state.
 *
 * Issues card.sleep to suspend Notecard modem/MCU.  The Notecard will
 * wake automatically for the next sync based on its internal schedule, or
 * can be woken via ATTN pin or I2C activity.
 *
 * @param sleep_seconds  Suggested sleep duration in seconds (hint only).
 * @return               NOTECARD_OK on success.
 */
NotecardStatus_t notecard_sleep(uint32_t sleep_seconds);

/**
 * @brief Return a pointer to a static human-readable string for a status code.
 */
const char *notecard_status_str(NotecardStatus_t s);
