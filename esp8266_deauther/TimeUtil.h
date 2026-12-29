/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Pure time-string parser shared by the CLI and host tests (no Arduino dependency).
//
// Accepted forms (case-insensitive, surrounding whitespace ignored):
//   "1000"    -> 1000 ms (bare number = milliseconds, same as before)
//   "500ms"   -> 500 ms
//   "10s"     -> 10000 ms
//   "2m"      -> 120000 ms
//   "1min"    -> 60000 ms
// Malformed input returns 0; overflowing input saturates at 0xFFFFFFFF.

#pragma once

#include <stdint.h>
#include <string.h>

inline uint32_t parseTimeMs(const char* text) {
    if (text == NULL) return 0;

    // trim leading/trailing whitespace
    while ((*text == ' ') || (*text == '\t') || (*text == '\r') || (*text == '\n')) text++;

    size_t len = strlen(text);

    while ((len > 0) && ((text[len - 1] == ' ') || (text[len - 1] == '\t') ||
                         (text[len - 1] == '\r') || (text[len - 1] == '\n'))) {
        len--;
    }

    if (len == 0) return 0;

    // copy to a small lowercase buffer for suffix detection
    char lower[24];

    if (len >= sizeof(lower)) return 0;

    for (size_t i = 0; i < len; i++) {
        char c = text[i];
        lower[i] = ((c >= 'A') && (c <= 'Z')) ? (char)(c - 'A' + 'a') : c;
    }
    lower[len] = '\0';

    uint32_t multiplier = 1;
    size_t   numLen     = len;

    if ((len >= 2) && (lower[len - 2] == 'm') && (lower[len - 1] == 's')) {
        multiplier = 1;
        numLen     = len - 2;
    } else if ((len >= 3) && (lower[len - 3] == 'm') && (lower[len - 2] == 'i') && (lower[len - 1] == 'n')) {
        multiplier = 60000;
        numLen     = len - 3;
    } else if (lower[len - 1] == 's') {
        multiplier = 1000;
        numLen     = len - 1;
    } else if (lower[len - 1] == 'm') {
        multiplier = 60000;
        numLen     = len - 1;
    }

    if (numLen == 0) return 0;

    uint32_t value = 0;

    for (size_t i = 0; i < numLen; i++) {
        char c = lower[i];

        // trailing spaces between number and suffix are tolerated
        if ((c == ' ') && (multiplier > 1)) break;

        if ((c < '0') || (c > '9')) return 0; // reject malformed values instead of silently coercing to 0

        uint8_t digit = (uint8_t)(c - '0');

        if (value > (0xFFFFFFFFUL - digit) / 10) return 0xFFFFFFFFUL;

        value = value * 10 + digit;
    }

    if (value > (0xFFFFFFFFUL / multiplier)) return 0xFFFFFFFFUL;

    return value * multiplier;
}
