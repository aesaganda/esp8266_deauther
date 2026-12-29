/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Host self-check for LanguageCodes.h (no Arduino toolchain needed):
//   g++ -std=c++11 -Wall -Wextra -Werror test_language_codes.cpp -o test_language_codes && ./test_language_codes

#include "../LanguageCodes.h"
#include <cassert>
#include <cstdio>

int main() {
    assert(languageCodeSupported("en"));
    assert(languageCodeSupported("de"));
    assert(languageCodeSupported("tr") == false); // no bundled tr.lang
    assert(languageCodeSupported("pt") == false); // no bundled pt.lang (ptbr cannot fit settings)
    assert(languageCodeSupported("ptbr") == false); // does not fit settings char[3]
    assert(languageCodeSupported("tlh") == false);  // does not fit settings char[3]
    assert(languageCodeSupported("EN") == false);   // codes are stored lower-case
    assert(languageCodeSupported("") == false);
    assert(languageCodeSupported("eng") == false);
    assert(languageCodeSupported(NULL) == false);
    assert(languageCodeSupported("e") == false);

    printf("test_language_codes: all assertions passed\n");
    return 0;
}