/**
 * @file notecard_transport.cpp
 * @brief Blues Wireless Notecard transport implementation.
 *
 * Library dependency:
 *   Blues note-c (https://github.com/blues/note-c) — available via Arduino
 *   Library Manager as "Blues Wireless Notecard" or as a PlatformIO lib.
 *
 * The note-c library uses a request/response JSON pattern:
 *   J *req = NoteNewRequest("hub.set");  // Create request
 *   JAddStringToObject(req, "product", UID);
 *   NoteRequest(req);                    // Send (frees req internally)
 *
 * Alternatively, the higher-level Notecard.h Arduino wrapper may be used.
 * This file uses the lower-level note-c API for maximum portability.
 */

#include "notecard_transport.h"
#include <Wire.h>

// Include note-c library header — adjust path if needed for your build system
// PlatformIO: add "blues/note-c" to lib_deps in platformio.ini
// Arduino IDE: install "Blues Wireless Notecard" library
#if __has_include(<Notecard.h>)
#  include <Notecard.h>
   static Notecard notecard;
#  define USE_NOTECARD_ARDUINO_LIB 1
#elif __has_include(<note.h>)
#  include <note.h>
#  define USE_NOTECARD_ARDUINO_LIB 0
#else
#  warning "notecard_transport.cpp: Neither Notecard.h nor note.h found."
#  warning "Install 'Blues Wireless Notecard' library and retry."
#  define USE_NOTECARD_ARDUINO_LIB 0
#  define NOTE_C_NOT_FOUND 1
#endif

#include <stdio.h>
#include <string.h>

// ---------------------------------------------------------------------------
NotecardStatus_t notecard_init(void) {
#ifdef NOTE_C_NOT_FOUND
    return NOTECARD_ERR_IO;
#endif

#if USE_NOTECARD_ARDUINO_LIB
    // Initialise using the Arduino Notecard wrapper
#if FEATURE_NOTECARD_I2C
    notecard.begin();   // Default: Wire, address 0x17
#else
    notecard.begin(Serial1, NOTECARD_BAUD_RATE);
#endif

    // Set hub/product UID
    {
        J *req = notecard.newRequest("hub.set");
        if (req) {
            JAddStringToObject(req, "product", NOTECARD_PRODUCT_UID);
            JAddStringToObject(req, "mode", "periodic");
            notecard.sendRequest(req);
        }
    }
#else
    // Raw note-c initialisation
#if FEATURE_NOTECARD_I2C
    NoteInitI2C();
#else
    NoteInitSerial(&Serial1, NOTECARD_BAUD_RATE);
#endif

    J *req = NoteNewRequest("hub.set");
    if (req) {
        JAddStringToObject(req, "product", NOTECARD_PRODUCT_UID);
        JAddStringToObject(req, "mode", "periodic");
        NoteRequest(req);
    }
#endif

    return NOTECARD_OK;
}

// ---------------------------------------------------------------------------
NotecardStatus_t notecard_send_note(const char *note_file,
                                    const char *json_body,
                                    bool        sync_now) {
#ifdef NOTE_C_NOT_FOUND
    (void)note_file; (void)json_body; (void)sync_now;
    return NOTECARD_ERR_IO;
#endif

#if USE_NOTECARD_ARDUINO_LIB
    J *req = notecard.newRequest("note.add");
#else
    J *req = NoteNewRequest("note.add");
#endif
    if (!req) return NOTECARD_ERR_IO;

    JAddStringToObject(req, "file", note_file);
    JAddBoolToObject(req, "sync", sync_now);

    // Parse the body string into a J object to embed in the request
    J *body = JParse(json_body);
    if (!body) {
        JDelete(req);
        return NOTECARD_ERR_PARSE;
    }
    JAddItemToObject(req, "body", body);

#if USE_NOTECARD_ARDUINO_LIB
    J *rsp = notecard.requestAndResponse(req);
#else
    J *rsp = NoteRequestResponse(req);
#endif

    if (!rsp) return NOTECARD_ERR_TIMEOUT;

    bool err = JContainsString(rsp, "err");
    JDelete(rsp);
    return err ? NOTECARD_ERR_IO : NOTECARD_OK;
}

// ---------------------------------------------------------------------------
NotecardStatus_t notecard_recv_note(const char *note_file,
                                    char       *out_buf,
                                    uint16_t    out_buf_len,
                                    bool       &found) {
    found = false;
#ifdef NOTE_C_NOT_FOUND
    return NOTECARD_ERR_IO;
#endif

#if USE_NOTECARD_ARDUINO_LIB
    J *req = notecard.newRequest("note.get");
#else
    J *req = NoteNewRequest("note.get");
#endif
    if (!req) return NOTECARD_ERR_IO;

    JAddStringToObject(req, "file", note_file);
    JAddBoolToObject(req, "delete", true);  // Consume the note

#if USE_NOTECARD_ARDUINO_LIB
    J *rsp = notecard.requestAndResponse(req);
#else
    J *rsp = NoteRequestResponse(req);
#endif

    if (!rsp) return NOTECARD_ERR_TIMEOUT;

    // Check for "note not found" (not an error)
    if (JContainsString(rsp, "err")) {
        JDelete(rsp);
        found = false;
        return NOTECARD_OK;
    }

    J *body = JGetObject(rsp, "body");
    if (body && out_buf && out_buf_len > 0) {
        char *serialised = JPrint(body);
        if (serialised) {
            strncpy(out_buf, serialised, out_buf_len - 1);
            out_buf[out_buf_len - 1] = '\0';
            NoteFree(serialised);
            found = true;
        }
    }

    JDelete(rsp);
    return NOTECARD_OK;
}

// ---------------------------------------------------------------------------
NotecardStatus_t notecard_sync(void) {
#ifdef NOTE_C_NOT_FOUND
    return NOTECARD_ERR_IO;
#endif

#if USE_NOTECARD_ARDUINO_LIB
    J *req = notecard.newRequest("hub.sync");
#else
    J *req = NoteNewRequest("hub.sync");
#endif
    if (!req) return NOTECARD_ERR_IO;

#if USE_NOTECARD_ARDUINO_LIB
    J *rsp = notecard.requestAndResponse(req);
#else
    J *rsp = NoteRequestResponse(req);
#endif

    if (!rsp) return NOTECARD_ERR_TIMEOUT;
    bool err = JContainsString(rsp, "err");
    JDelete(rsp);
    return err ? NOTECARD_ERR_IO : NOTECARD_OK;
}

// ---------------------------------------------------------------------------
NotecardStatus_t notecard_get_status(bool &connected, bool &synced) {
    connected = false;
    synced    = false;
#ifdef NOTE_C_NOT_FOUND
    return NOTECARD_ERR_IO;
#endif

#if USE_NOTECARD_ARDUINO_LIB
    J *req = notecard.newRequest("hub.status");
#else
    J *req = NoteNewRequest("hub.status");
#endif
    if (!req) return NOTECARD_ERR_IO;

#if USE_NOTECARD_ARDUINO_LIB
    J *rsp = notecard.requestAndResponse(req);
#else
    J *rsp = NoteRequestResponse(req);
#endif

    if (!rsp) return NOTECARD_ERR_TIMEOUT;

    const char *status = JGetString(rsp, "status");
    if (status) {
        connected = (strstr(status, "connected") != nullptr);
        synced    = (strstr(status, "{sync}") != nullptr);
    }
    JDelete(rsp);
    return NOTECARD_OK;
}

// ---------------------------------------------------------------------------
NotecardStatus_t notecard_sleep(uint32_t sleep_seconds) {
#ifdef NOTE_C_NOT_FOUND
    (void)sleep_seconds;
    return NOTECARD_ERR_IO;
#endif

#if USE_NOTECARD_ARDUINO_LIB
    J *req = notecard.newRequest("card.sleep");
#else
    J *req = NoteNewRequest("card.sleep");
#endif
    if (!req) return NOTECARD_ERR_IO;

    JAddNumberToObject(req, "seconds", static_cast<double>(sleep_seconds));

#if USE_NOTECARD_ARDUINO_LIB
    notecard.sendRequest(req);  // Fire-and-forget
#else
    NoteRequest(req);
#endif

    return NOTECARD_OK;
}

// ---------------------------------------------------------------------------
const char *notecard_status_str(NotecardStatus_t s) {
    switch (s) {
        case NOTECARD_OK:          return "OK";
        case NOTECARD_ERR_TIMEOUT: return "TIMEOUT";
        case NOTECARD_ERR_IO:      return "IO_ERROR";
        case NOTECARD_ERR_PARSE:   return "PARSE_ERROR";
        case NOTECARD_ERR_BUSY:    return "BUSY";
        case NOTECARD_ERR_NOCONN:  return "NO_CONN";
        default:                   return "UNKNOWN";
    }
}
