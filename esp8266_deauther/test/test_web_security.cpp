/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Host self-check for WebSecurity.h (no Arduino toolchain needed):
//   g++ -std=c++11 -Wall -Wextra -Werror test_web_security.cpp -o test_web_security && ./test_web_security

#include "../WebSecurity.h"
#include <cassert>
#include <cstdio>

using namespace web_security;

static void testCommandAllowlist() {
    // Commands the web UI actually uses must remain available.
    assert(webCommandAllowed("scan aps -ch all", true));
    assert(webCommandAllowed("scan stations -t 15s -ch all", true));
    assert(webCommandAllowed("scan wifi -t 60s", true));
    assert(webCommandAllowed("save scan", true));
    assert(webCommandAllowed("save names", true));
    assert(webCommandAllowed("save ssids", true));
    assert(webCommandAllowed("save settings", true));
    assert(webCommandAllowed("select aps", true));
    assert(webCommandAllowed("deselect station 0", true));
    assert(webCommandAllowed("select name 1", true));
    assert(webCommandAllowed("remove ap 0", true));
    assert(webCommandAllowed("remove station 1", true));
    assert(webCommandAllowed("remove name 2", true));
    assert(webCommandAllowed("remove ssid 3", true));
    assert(webCommandAllowed("remove ssids", true));
    assert(webCommandAllowed("add ssid \"My WiFi\" -wpa2", true));
    assert(webCommandAllowed("add name \"Phone\" -ap 0", true));
    assert(webCommandAllowed("replace name 0 -n \"My Phone\" -m \"00:11:22:33:44:55\" -ch 1", true));
    assert(webCommandAllowed("replace ssid 0 -n \"My WiFi\" -wpa2", true));
    assert(webCommandAllowed("set idsDeauthThreshold \"10\"", true));
    assert(webCommandAllowed("set ssid \"My AP\"", true));
    assert(webCommandAllowed("enable random 10", true));
    assert(webCommandAllowed("disable random", true));
    assert(webCommandAllowed("ids on", true));
    assert(webCommandAllowed("ids off", true));
    assert(webCommandAllowed("ids status", true));
    assert(webCommandAllowed("ids ack", true));
    assert(webCommandAllowed("ids log", true));
    assert(webCommandAllowed("ids clear", true));
    assert(webCommandAllowed("ids", true));
    assert(webCommandAllowed("attack -d", true));
    assert(webCommandAllowed("attack -b -d -p", true));
    assert(webCommandAllowed("stop attack", true));
    assert(webCommandAllowed("stopap", true));
    assert(webCommandAllowed("reset", true));
    assert(webCommandAllowed("save settings", true));
    assert(webCommandAllowed("reboot", true));

    // Attack commands are rejected in defensive-only builds, but monitoring
    // commands keep working.
    assert(!webCommandAllowed("attack -d", false));
    assert(!webCommandAllowed("attack", false));
    assert(webCommandAllowed("ids ack", false));
    assert(webCommandAllowed("scan wifi -t 60s", false));
    assert(webCommandAllowed("stop attack", false));

    // Dangerous file/flash/shell-like primitives are never exposed.
    assert(!webCommandAllowed("format", true));
    assert(!webCommandAllowed("format filesystem", true));
    assert(!webCommandAllowed("reset;;save settings", true));
    assert(!webCommandAllowed("stopap;;format", false));
    assert(!webCommandAllowed("delete settings.json", true));
    assert(!webCommandAllowed("write settings.json foo", true));
    assert(!webCommandAllowed("run autostart.txt", true));
    assert(!webCommandAllowed("load settings", true));
    assert(!webCommandAllowed("copy a b", true));
    assert(!webCommandAllowed("rename a b", true));
    assert(!webCommandAllowed("remove file /autostart.txt", true));
    assert(!webCommandAllowed("replace file 1 x", true));
    assert(!webCommandAllowed("send custom 001122", true));
    assert(!webCommandAllowed("send deauth 001122334455 66778899aabb 1 1", true));
    assert(!webCommandAllowed("rice", true));
    assert(!webCommandAllowed("delay 1000", true));
    assert(!webCommandAllowed("print /settings.json", true));
    assert(!webCommandAllowed("startap", true));
    assert(!webCommandAllowed("led 255 0 0", true));

    // Leading whitespace used to bypass a naive prefix blocklist; tokens must
    // be trimmed and checked the same way the CLI parses them.
    assert(!webCommandAllowed("  format", true));
    assert(!webCommandAllowed("\tformat", true));
    assert(!webCommandAllowed(" \t format", true));
    assert(!webCommandAllowed("format\r\n", true));
    assert(webCommandAllowed("  ids ack  ", true));

    // Newlines could split commands after CLI normalisation; reject controls.
    assert(!webCommandAllowed("ids ack\nformat", true));
    assert(!webCommandAllowed("ids ack\rformat", true));

    // "save <type> <file>" can write arbitrary files in the CLI; the web API
    // must only accept the two-word form.
    assert(!webCommandAllowed("save ssids /settings.json", true));
    assert(!webCommandAllowed("save names autostart.txt", true));
    assert(!webCommandAllowed("save scan /tmp/foo", true));
    assert(!webCommandAllowed("save", true));
    assert(!webCommandAllowed("save ssids extra extra2", true));

    // Unknown commands / missing required arguments.
    assert(!webCommandAllowed("", true));
    assert(!webCommandAllowed("   ", true));
    assert(!webCommandAllowed("unknown", true));
    assert(!webCommandAllowed("ids explode", true));
    assert(!webCommandAllowed("ids on extra", true));
    assert(!webCommandAllowed("remove", true));
    assert(!webCommandAllowed("add", true));
    assert(!webCommandAllowed("add ssid", true));
    assert(!webCommandAllowed("replace file 1 x", true));
    assert(!webCommandAllowed("enable random", true));
    assert(!webCommandAllowed("enable random 10 extra", true));
    assert(!webCommandAllowed("disable", true));
    assert(!webCommandAllowed("reset 1", true));
    assert(!webCommandAllowed("reboot now", true));
    assert(!webCommandAllowed("stopap now", true));
    assert(!webCommandAllowed("select file", true));
    assert(!webCommandAllowed("deselect file", true));

    // Case-insensitive matching like the CLI, but still allowlist-checked.
    assert(webCommandAllowed("IDS ACK", true));
    assert(webCommandAllowed("Scan APs", true));
    assert(!webCommandAllowed("FoRmAt", true));
    assert(!webCommandAllowed("ATTACK -d", false));

    // The UI quotes and escapes untrusted SSID/name values (quoteArg): a
    // semicolon is emitted as "\;" so a crafted SSID never forms a raw ";;"
    // command separator and remains within the allowlist.
    assert(webCommandAllowed("add name \"x\\;\\;format\\;\\;\" -ap 0", true));
    assert(webCommandAllowed("replace ssid 0 -n \"x\\;\\;format\\;\\;\" -wpa2", true));
    assert(webCommandAllowed("set ssid \"x\\;\\;format\\;\\;\"", true));
    assert(webCommandAllowed("set password \"a\\;\\;b\"", true));
    // Unescaped separators from any client are still rejected outright.
    assert(!webCommandAllowed("add name \"x\";;format;;\" -ap 0", true));
    assert(!webCommandAllowed("replace ssid 0 -n \"x\";;format;;\" -wpa2", true));
    assert(!webCommandAllowed("set ssid \"x\";;format;;\"", true));

    // Read-only attack status remains available in defensive-only builds.
    assert(webCommandAllowed("attack status", false));
    assert(!webCommandAllowed("attack status on", false));
    assert(!webCommandAllowed("attack -d", false));

    // Oversized input is rejected before parsing.
    char tooLong[WEB_API_MAX_COMMAND_LENGTH + 32];
    memset(tooLong, 'a', sizeof(tooLong) - 1);
    tooLong[sizeof(tooLong) - 1] = '\0';
    assert(!webCommandAllowed(tooLong, true));
    assert(!webCommandAllowed(NULL, true));
}

static void testSameOrigin() {
    // Same host, no port.
    assert(webSameOrigin("192.168.4.1", "http://192.168.4.1", NULL));
    assert(webSameOrigin("192.168.4.1", NULL, "http://192.168.4.1/scan.html"));
    assert(webSameOrigin("192.168.4.1", "http://192.168.4.1", "http://192.168.4.1/attack.html"));
    assert(webSameOrigin("deauth.me", "http://deauth.me", NULL));

    // Explicit/implicit default port 80.
    assert(webSameOrigin("192.168.4.1:80", "http://192.168.4.1", NULL));
    assert(webSameOrigin("192.168.4.1", "http://192.168.4.1:80", NULL));
    assert(webSameOrigin("192.168.4.1:80", "http://192.168.4.1:80", NULL));

    // Non-default port must match exactly.
    assert(webSameOrigin("192.168.4.1:8080", "http://192.168.4.1:8080", NULL));
    assert(!webSameOrigin("192.168.4.1:8080", "http://192.168.4.1", NULL));
    assert(!webSameOrigin("192.168.4.1", "http://192.168.4.1:8080", NULL));
    assert(!webSameOrigin("192.168.4.1:8080", "http://192.168.4.1:8081", NULL));

    // HTTPS is a different origin for this HTTP-only server.
    assert(!webSameOrigin("192.168.4.1", "https://192.168.4.1", NULL));
    assert(!webSameOrigin("192.168.4.1", NULL, "https://192.168.4.1/scan.html"));

    // The old substring check accepted these; exact authority matching must not.
    assert(!webSameOrigin("192.168.4.1", "http://192.168.4.1.evil.example", NULL));
    assert(!webSameOrigin("192.168.4.1", "http://evil.example/?192.168.4.1", NULL));
    assert(!webSameOrigin("192.168.4.1", "http://evil.example/192.168.4.1", NULL));
    assert(!webSameOrigin("192.168.4.1", NULL, "http://evil.example/?192.168.4.1"));
    assert(!webSameOrigin("192.168.4.1", "http://192.168.4.10", NULL));
    assert(!webSameOrigin("192.168.4.1", "http://192.168.4.1@evil.example", NULL));
    assert(!webSameOrigin("192.168.4.1", "http://evil.example@192.168.4.1", NULL));
    assert(!webSameOrigin("192.168.4.1", "http://192.168.4.1:80@evil.example", NULL));
    assert(!webSameOrigin("192.168.4.1", "http://evil.example\\@192.168.4.1", NULL));

    // Only http(s) origins are accepted; junk schemes and malformed values fail.
    assert(!webSameOrigin("192.168.4.1", "javascript:alert(1)", NULL));
    assert(!webSameOrigin("192.168.4.1", "//192.168.4.1", NULL));
    assert(!webSameOrigin("192.168.4.1", "http://", NULL));
    assert(!webSameOrigin("192.168.4.1", "http://192.168.4.1:0", NULL));
    assert(!webSameOrigin("192.168.4.1", "http://192.168.4.1:99999", NULL));
    assert(!webSameOrigin("192.168.4.1", "http://192.168.4.1:abc", NULL));
    assert(!webSameOrigin("", "http://192.168.4.1", NULL));
    assert(!webSameOrigin(":80", "http://:80", NULL));

    // Browser privacy settings can omit Origin and Referer. The mandatory
    // X-Requested-With header is checked separately; with no context to compare
    // against, the request is not rejected on origin grounds.
    assert(webSameOrigin("192.168.4.1", NULL, NULL));
    assert(webSameOrigin("192.168.4.1", "", ""));
    assert(webSameOrigin("192.168.4.1", NULL, ""));
    assert(webSameOrigin("192.168.4.1", "", NULL));

    // Case-insensitive hostnames and IPv6 literals.
    assert(webSameOrigin("DEAUTH.ME", "http://deauth.me", NULL));
    assert(webSameOrigin("[::1]", "http://[::1]", NULL));
    assert(webSameOrigin("[::1]:80", "http://[::1]:80", NULL));
    assert(!webSameOrigin("[::1]", "http://[::2]", NULL));
    assert(!webSameOrigin("[::1]:8080", "http://[::1]", NULL));

    // Referer may contain a path, query and fragment.
    assert(webSameOrigin("192.168.4.1", NULL, "http://192.168.4.1/settings.html?x=1#y"));
    assert(!webSameOrigin("192.168.4.1", NULL, "http://192.168.4.1.evil.example/x"));

    // Both headers must match when both are present.
    assert(webSameOrigin("192.168.4.1", "http://192.168.4.1", "http://evil.example/x") == false);
    assert(webSameOrigin("192.168.4.1", "http://evil.example", "http://192.168.4.1/x") == false);
    assert(webSameOrigin("192.168.4.1", "http://192.168.4.1", "http://192.168.4.1/x") == true);
}

int main() {
    testCommandAllowlist();
    testSameOrigin();
    printf("test_web_security: all assertions passed\n");
    return 0;
}
