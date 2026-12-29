/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Pure, Arduino-free checksum helpers (host-testable, see test/test_checksum.cpp).

#pragma once

#include <stdint.h>
#include <stddef.h>

// Standard CRC32 (IEEE 802.3 polynomial, reflected).
inline uint32_t crc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFUL;

    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320UL & (uint32_t)(-(int32_t)(crc & 1)));
        }
    }

    return ~crc;
}
