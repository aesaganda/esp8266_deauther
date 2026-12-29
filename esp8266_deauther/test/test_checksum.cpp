/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Self-check for Checksum.h (no Arduino toolchain needed):
//   g++ -std=c++11 -Wall -Wextra test_checksum.cpp -o test_checksum && ./test_checksum

#include "../Checksum.h"
#include <cassert>
#include <cstdio>

int main() {
    // standard CRC32 check value for "123456789"
    const char* text = "123456789";
    assert(crc32((const uint8_t*)text, 9) == 0xCBF43926UL);

    assert(crc32(NULL, 0) == 0x00000000UL);
    assert(crc32((const uint8_t*)"", 0) == 0x00000000UL);

    // single bit flip must change the checksum
    uint8_t data[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    uint32_t base   = crc32(data, sizeof(data));
    data[3] ^= 0x01;
    assert(crc32(data, sizeof(data)) != base);

    // deterministic for identical input
    data[3] ^= 0x01;
    assert(crc32(data, sizeof(data)) == base);

    printf("test_checksum: all assertions passed\n");
    return 0;
}
