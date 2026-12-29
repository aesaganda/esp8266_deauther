/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Host self-check for JsonEscape.h (no Arduino toolchain needed):
//   g++ -std=c++11 -Wall -Wextra -Werror test_json_escape.cpp -o test_json_escape && ./test_json_escape

#include "../JsonEscape.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static void expect(const char* input, const char* expected) {
    char out[128];
    memset(out, 0xAA, sizeof(out));
    size_t n = jsonEscape(input, out, sizeof(out));

    assert(n == strlen(expected));
    assert(strcmp(out, expected) == 0);
}

int main() {
    expect("", "");
    expect("plain text", "plain text");
    expect("quote: \" and backslash: \\", "quote: \\\" and backslash: \\\\");
    expect("line1\nline2\tindented\r\n", "line1\\nline2\\tindented\\r\\n");
    expect("bell\x07 backspace\x08 formfeed\x0C", "bell\\u0007 backspace\\b formfeed\\f");
    expect("del\x7F", "del\\u007f");
    expect("nul byte is impossible here", "nul byte is impossible here");

    // Non-ASCII bytes stay untouched (UTF-8 must remain valid JSON).
    expect("WiFi \xC3\xA7ok g\xC3\xBCzel", "WiFi \xC3\xA7ok g\xC3\xBCzel");

    // NULL / zero-size output must not crash.
    char out[8];
    assert(jsonEscape(NULL, out, sizeof(out)) == 0);
    assert(out[0] == '\0');
    assert(jsonEscape("abc", NULL, 10) == 0);
    assert(jsonEscape("abc", out, 0) == 0);

    // Buffer truncation stops at an escape boundary and always NUL-terminates.
    char tiny[6];
    memset(tiny, 0xAA, sizeof(tiny));
    size_t n = jsonEscape("a\nb\nc", tiny, sizeof(tiny));
    assert(n == 4);
    assert(strcmp(tiny, "a\\nb") == 0);
    assert(tiny[4] == '\0');

    // No partial escape sequence may be left behind.
    char partial[3];
    memset(partial, 0xAA, sizeof(partial));
    assert(jsonEscape("a\n", partial, sizeof(partial)) == 1);
    assert(strcmp(partial, "a") == 0);

    char one[1] = { 'X' };
    assert(jsonEscape("abc", one, sizeof(one)) == 0);
    assert(one[0] == '\0');

    // A character that expands to six bytes does not fit in a two-byte buffer.
    char two[2];
    assert(jsonEscape("\x01", two, sizeof(two)) == 0);
    assert(two[0] == '\0');

    printf("test_json_escape: all assertions passed\n");
    return 0;
}
