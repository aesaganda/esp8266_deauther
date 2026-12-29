/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Pure JSON string escaping (no Arduino/ESP8266 dependencies) so it can be
// unit-tested on a host. Used by functions.h escape() for scan/name/SSID/IDS
// state output; JSON payloads with newlines, tabs or control characters must
// stay valid JSON even though SSIDs and device names are untrusted input.

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Escape one byte for inclusion inside a JSON string literal (without the
// surrounding quotes). Writes at most 6 bytes and returns the number written.
// `out` must have room for at least 6 bytes.
inline size_t jsonEscapeChar(unsigned char c, char* out) {
    switch (c) {
        case '"':
            out[0] = '\\';
            out[1] = '"';
            return 2;

        case '\\':
            out[0] = '\\';
            out[1] = '\\';
            return 2;

        case '\b':
            out[0] = '\\';
            out[1] = 'b';
            return 2;

        case '\f':
            out[0] = '\\';
            out[1] = 'f';
            return 2;

        case '\n':
            out[0] = '\\';
            out[1] = 'n';
            return 2;

        case '\r':
            out[0] = '\\';
            out[1] = 'r';
            return 2;

        case '\t':
            out[0] = '\\';
            out[1] = 't';
            return 2;

        default:
            break;
    }

    if ((c < 0x20) || (c == 0x7F)) {
        static const char hex[] = "0123456789abcdef";

        out[0] = '\\';
        out[1] = 'u';
        out[2] = '0';
        out[3] = '0';
        out[4] = hex[(c >> 4) & 0x0F];
        out[5] = hex[c & 0x0F];
        return 6;
    }

    out[0] = (char)c;
    return 1;
}

// Escape a NUL-terminated string into `out`. The result is always NUL
// terminated when outSize > 0; truncation happens only at escape boundaries.
inline size_t jsonEscape(const char* in, char* out, size_t outSize) {
    if ((out == NULL) || (outSize == 0)) return 0;

    out[0] = '\0';
    if (in == NULL) return 0;

    size_t written = 0;

    for (; *in != '\0'; in++) {
        char   tmp[6];
        size_t n = jsonEscapeChar((unsigned char)*in, tmp);

        if (written + n + 1 > outSize) break;

        memcpy(out + written, tmp, n);
        written += n;
    }

    out[written] = '\0';
    return written;
}
