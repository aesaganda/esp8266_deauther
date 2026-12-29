/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Supported web-interface language codes. Kept pure so host tests and the
// firmware use the same allowlist. The settings struct stores the code in a
// 3-byte buffer ("xx\0"), so only two-letter codes can be persisted there.

#pragma once

#include <stddef.h>
#include <string.h>

inline bool languageCodeSupported(const char* code) {
    if (code == NULL) return false;

    size_t len = strlen(code);
    if (len != 2) return false;

    static const char* const supported[] = {
        "cn", "cs", "da", "de", "en", "es", "fi", "fr", "hu", "in",
        "it", "ja", "ko", "nl", "pl", "ro", "ru", "th", "uk"
    };

    for (size_t i = 0; i < (sizeof(supported) / sizeof(supported[0])); i++) {
        if ((code[0] == supported[i][0]) && (code[1] == supported[i][1])) return true;
    }
    return false;
}