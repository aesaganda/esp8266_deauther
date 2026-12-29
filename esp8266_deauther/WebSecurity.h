/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Pure web-request policy helpers, deliberately free of Arduino/ESP8266 types so
// they can be compiled and unit-tested on a PC (see test/test_web_security.cpp).
//
// Two independent layers protect the browser-facing API:
//   1. webCommandAllowed() - allowlist of CLI commands needed by the web UI.
//      It rejects dangerous file/flash primitives, raw packet sends and any
//      multi-command (";;") request that could smuggle them in.
//   2. webSameOrigin() - exact authority comparison for Origin / Referer so a
//      prefix/substring trick cannot bypass the same-origin check.

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifndef WEB_API_MAX_COMMAND_LENGTH
  #define WEB_API_MAX_COMMAND_LENGTH 512
#endif

namespace web_security {

inline char asciiLower(char c) {
    return ((c >= 'A') && (c <= 'Z')) ? (char)(c - 'A' + 'a') : c;
}

inline bool equalsIgnoreCase(const char* a, size_t aLen, const char* b, size_t bLen) {
    if (aLen != bLen) return false;

    for (size_t i = 0; i < aLen; i++) {
        if (asciiLower(a[i]) != asciiLower(b[i])) return false;
    }
    return true;
}

inline bool tokenIs(const char* token, size_t tokenLen, const char* literal) {
    return equalsIgnoreCase(token, tokenLen, literal, strlen(literal));
}

// Check a token against a comma-separated list of accepted keywords.
inline bool tokenInList(const char* token, size_t tokenLen, const char* list) {
    const char* p = list;

    while (*p) {
        const char* start = p;

        while (*p && (*p != ',')) p++;

        if (equalsIgnoreCase(token, tokenLen, start, (size_t)(p - start))) return true;
        if (*p == ',') p++;
    }
    return false;
}

inline void copyToken(const char* in, size_t len, char* out, size_t outSize) {
    if (outSize == 0) return;

    size_t n = (len < (outSize - 1)) ? len : (outSize - 1);
    memcpy(out, in, n);
    out[n] = '\0';
}

// Allow only the CLI subset the web UI actually needs.
// Anything that can write/delete/flash files, run scripts, send raw packets or
// chain additional commands is rejected. Attack controls are additionally
// gated so DEFENSIVE_ONLY builds can expose only monitoring.
inline bool webCommandAllowed(const char* input, bool allowAttack) {
    if (input == NULL) return false;

    size_t len = strlen(input);

    if ((len == 0) || (len > WEB_API_MAX_COMMAND_LENGTH)) return false;

    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)input[i];

        // CLI can split commands on newlines and ignores CR; never accept
        // control characters from the web API.
        if ((c < 0x20) || (c == 0x7F)) return false;
    }

    // The CLI supports ";;" command chaining. The web UI sends one command per
    // request; rejecting chains keeps every request within this allowlist.
    if (strstr(input, ";;") != NULL) return false;

    const char* p = input;
    while (*p == ' ') p++;
    if (*p == '\0') return false;

    const char* firstStart = p;
    while (*p && (*p != ' ')) p++;
    size_t firstLen = (size_t)(p - firstStart);

    while (*p == ' ') p++;

    const char* secondStart = p;
    while (*p && (*p != ' ')) p++;
    size_t secondLen = (size_t)(p - secondStart);

    // Count whitespace-delimited words. This is intentionally conservative for
    // commands where arguments are plain tokens; commands with quoted values
    // (set/add/replace/remove/select) only check the first two tokens.
    uint16_t wordCount = 0;
    bool inWord         = false;
    for (size_t i = 0; i < len; i++) {
        if (input[i] == ' ') {
            inWord = false;
        } else if (!inWord) {
            inWord = true;
            wordCount++;
        }
    }

    char first[16];
    char second[16];

    // Tokens longer than the small scratch buffers cannot match any allowed
    // keyword because comparisons use the original lengths; no need to reject
    // here (for example "set idsDeauthThreshold ..." has a long second token).
    copyToken(firstStart, firstLen, first, sizeof(first));
    copyToken(secondStart, secondLen, second, sizeof(second));

    // Monitoring / IDS
    if (tokenIs(first, firstLen, "ids")) {
        if (wordCount == 1) return true;
        return (wordCount == 2) && tokenInList(second, secondLen, "on,off,status,ack,log,clear");
    }

    // State saves: exactly two words so the optional "<file>" form of
    // "save <type> <file>" (which can write arbitrary paths) is unreachable.
    if (tokenIs(first, firstLen, "save")) {
        if (wordCount != 2) return false;
        return tokenInList(second, secondLen, "scan,ap,aps,station,stations,name,names,ssid,ssids,setting,settings");
    }

    // Scanning / monitoring. Mode and flags are validated by the CLI itself;
    // scan cannot write files or send attack frames.
    if (tokenIs(first, firstLen, "scan")) return true;

    // Selection
    if (tokenIs(first, firstLen, "select") || tokenIs(first, firstLen, "deselect")) {
        if (wordCount == 1) return true;
        return tokenInList(second, secondLen, "all,ap,aps,station,stations,name,names");
    }

    // Removal: never expose "remove file"/"remove lines" style file primitives.
    if (tokenIs(first, firstLen, "remove")) {
        return (wordCount >= 2) && tokenInList(second, secondLen, "ap,aps,station,stations,name,names,ssid,ssids");
    }

    // Add / edit SSIDs and device names
    if (tokenIs(first, firstLen, "add")) {
        return (wordCount >= 3) && tokenInList(second, secondLen, "ssid,ssids,name,names");
    }
    if (tokenIs(first, firstLen, "replace")) {
        return (wordCount >= 3) && tokenInList(second, secondLen, "ssid,ssids,name,names");
    }

    // Settings: keys and values are strictly validated inside the CLI setter.
    if (tokenIs(first, firstLen, "set")) return true;

    // SSID random mode
    if (tokenIs(first, firstLen, "enable")) {
        return (wordCount == 3) && tokenIs(second, secondLen, "random");
    }
    if (tokenIs(first, firstLen, "disable")) {
        return (wordCount == 2) && tokenIs(second, secondLen, "random");
    }

    // Attack controls are available in the default build only. In defensive-
    // only builds read-only status reporting is still allowed. Raw "send" is
    // never exposed over the web API (the UI does not need it).
    if (tokenIs(first, firstLen, "attack")) {
        if (allowAttack) return true;
        return (wordCount == 2) && tokenIs(second, secondLen, "status");
    }

    // Benign lifecycle stops
    if (tokenIs(first, firstLen, "stop")) return true;
    if (tokenIs(first, firstLen, "stopap")) return wordCount == 1;
    if (tokenIs(first, firstLen, "reset")) return wordCount == 1;
    if (tokenIs(first, firstLen, "reboot")) return wordCount == 1;

    return false;
}

struct HostPort {
    char     host[64];
    uint16_t port;
    bool     hasPort;
    bool     valid;
};

inline HostPort parseHostPort(const char* value, size_t len) {
    HostPort     result;
    result.valid   = false;
    result.port    = 0;
    result.hasPort = false;
    result.host[0] = '\0';

    // Trim surrounding spaces (HTTP header values may be padded).
    while ((len > 0) && (value[0] == ' ')) {
        value++;
        len--;
    }
    while ((len > 0) && (value[len - 1] == ' ')) len--;

    if (len == 0) return result;

    const char* portStart = NULL;

    if (value[0] == '[') {
        // IPv6 literal: [addr] or [addr]:port
        const char* close = NULL;
        for (size_t i = 1; i < len; i++) {
            if (value[i] == ']') {
                close = value + i;
                break;
            }
        }
        if (close == NULL) return result;

        size_t hostLen = (size_t)(close - value) + 1;
        if (hostLen >= sizeof(result.host)) return result;
        memcpy(result.host, value, hostLen);
        result.host[hostLen] = '\0';

        if (hostLen == len) {
            result.valid = true;
            return result;
        }

        if (value[hostLen] != ':') return result;
        portStart = value + hostLen + 1;
    } else {
        // Count colons without brackets; more than one is ambiguous -> reject.
        const char* colon = NULL;
        for (size_t i = 0; i < len; i++) {
            if (value[i] == ':') {
                if (colon != NULL) return result; // reject ambiguous IPv6/non-bracketed host
                colon = value + i;
            }
        }

        if (colon == NULL) {
            if (len >= sizeof(result.host)) return result;
            memcpy(result.host, value, len);
            result.host[len] = '\0';
            result.valid     = true;
            return result;
        }

        size_t hostLen = (size_t)(colon - value);
        if ((hostLen == 0) || (hostLen >= sizeof(result.host))) return result;

        memcpy(result.host, value, hostLen);
        result.host[hostLen] = '\0';
        portStart            = colon + 1;
    }

    // Parse optional port (1..5 digits, 1..65535)
    size_t portLen = len - (size_t)(portStart - value);
    if ((portLen == 0) || (portLen > 5)) return result;

    uint32_t port = 0;
    for (size_t i = 0; i < portLen; i++) {
        if ((portStart[i] < '0') || (portStart[i] > '9')) return result;
        port = port * 10 + (uint32_t)(portStart[i] - '0');
    }

    if ((port == 0) || (port > 65535)) return result;

    result.port    = (uint16_t)port;
    result.hasPort = true;
    result.valid   = true;
    return result;
}

// Validate Origin or Referer against the Host header. Only an exact authority
// match (host + port) for http(s) URLs is accepted. For http, port 80 is the
// implicit default for a bare Host header; the ESP8266 web server listens on 80.
inline bool webOriginMatchesHost(const char* hostHeader, const char* url) {
    HostPort host = parseHostPort(hostHeader, strlen(hostHeader));

    if (!host.valid || (url == NULL)) return false;

    // A bare Host header means the default HTTP port (80); the ESP web server
    // always listens on port 80.
    uint16_t hostPort = host.hasPort ? host.port : 80;

    size_t urlLen = strlen(url);
    const char* p = url;
    uint16_t defaultPort = 80;

    if (urlLen >= 7 && equalsIgnoreCase(p, 7, "http://", 7)) {
        p      += 7;
        urlLen -= 7;
    } else if (urlLen >= 8 && equalsIgnoreCase(p, 8, "https://", 8)) {
        p      += 8;
        urlLen -= 8;
        defaultPort = 443;
    } else {
        return false;
    }

    // Authority ends at the first path/query/fragment delimiter.
    size_t authorityLen = 0;
    while ((authorityLen < urlLen) && (p[authorityLen] != '/') && (p[authorityLen] != '?') &&
           (p[authorityLen] != '#')) authorityLen++;

    if (authorityLen == 0) return false;

    // Never accept userinfo in an Origin/Referer authority.
    for (size_t i = 0; i < authorityLen; i++) {
        if (p[i] == '@') return false;
    }

    HostPort origin = parseHostPort(p, authorityLen);
    if (!origin.valid) return false;

    uint16_t originPort = origin.hasPort ? origin.port : defaultPort;

    return equalsIgnoreCase(host.host, strlen(host.host), origin.host, strlen(origin.host)) &&
           (hostPort == originPort);
}

inline bool webSameOrigin(const char* hostHeader, const char* origin, const char* referer) {
    const char* host = (hostHeader != NULL) ? hostHeader : "";
    const char* org  = (origin != NULL) ? origin : "";
    const char* ref  = (referer != NULL) ? referer : "";

    bool hasOrigin = (org[0] != '\0');
    bool hasRef    = (ref[0] != '\0');

    if (!hasOrigin && !hasRef) return true; // no browser origin context to validate

    HostPort hostPort = parseHostPort(host, strlen(host));
    if (!hostPort.valid) return false;

    if (hasOrigin && !webOriginMatchesHost(host, org)) return false;
    if (hasRef && !webOriginMatchesHost(host, ref)) return false;

    return true;
}

} // namespace web_security
