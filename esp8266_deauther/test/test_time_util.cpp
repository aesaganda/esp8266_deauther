/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Self-check for TimeUtil.h (no Arduino toolchain needed):
//   g++ -std=c++11 -Wall -Wextra test_time_util.cpp -o test_time_util && ./test_time_util

#include "../TimeUtil.h"
#include <cassert>
#include <cstdio>

int main() {
    assert(parseTimeMs(NULL) == 0);
    assert(parseTimeMs("") == 0);
    assert(parseTimeMs("   ") == 0);

    // bare numbers are milliseconds
    assert(parseTimeMs("0") == 0);
    assert(parseTimeMs("1000") == 1000);
    assert(parseTimeMs(" 250 ") == 250);

    // suffixes (case-insensitive)
    assert(parseTimeMs("500ms") == 500);
    assert(parseTimeMs("500MS") == 500);
    assert(parseTimeMs("10s") == 10000);
    assert(parseTimeMs("10S") == 10000);
    assert(parseTimeMs("2m") == 120000);
    assert(parseTimeMs("2min") == 120000);
    assert(parseTimeMs("1s ") == 1000);

    // malformed values are rejected (return 0) instead of silently doctored
    assert(parseTimeMs("abc") == 0);
    assert(parseTimeMs("5x") == 0);
    assert(parseTimeMs("-5") == 0);
    assert(parseTimeMs("s") == 0);
    assert(parseTimeMs("12.5s") == 0);

    // overflow saturates instead of wrapping
    assert(parseTimeMs("4294967295") == 0xFFFFFFFFUL);
    assert(parseTimeMs("99999999999999999999") == 0xFFFFFFFFUL);
    assert(parseTimeMs("9999999999s") == 0xFFFFFFFFUL);

    printf("test_time_util: all assertions passed\n");
    return 0;
}
