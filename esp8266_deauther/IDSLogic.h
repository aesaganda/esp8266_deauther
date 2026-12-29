/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Pure decision logic for the IDS module, deliberately free of Arduino/ESP8266 types
// so it can be compiled and unit-tested on a PC (see test/test_ids_logic.cpp).

#pragma once

#include <stdint.h>
#include <string.h>

enum IdsFrameKind : uint8_t {
    IDS_FRAME_OTHER = 0,
    IDS_FRAME_DEAUTH,
    IDS_FRAME_DISASSOC,
    IDS_FRAME_BEACON,
    IDS_FRAME_PROBE_REQ,
    IDS_FRAME_PROBE_RESP,
    IDS_FRAME_DATA
};

// Classify an 802.11 frame from its frame control byte (offset 12, protocol version 0).
// Kept pure so it can be unit-tested on a host without Arduino/ESP8266 headers.
inline uint8_t idsClassifyFrame(const uint8_t* buf, uint16_t len) {
    if ((buf == NULL) || (len < 24)) return IDS_FRAME_OTHER;

    uint8_t fc   = buf[12];
    uint8_t type = fc & 0x0C;

    if (type == 0x00) { // management frames
        switch (fc & 0xF0) {
            case 0x80: return IDS_FRAME_BEACON;
            case 0x40: return IDS_FRAME_PROBE_REQ;
            case 0x50: return IDS_FRAME_PROBE_RESP;
            case 0xC0: return (len >= 26) ? IDS_FRAME_DEAUTH : IDS_FRAME_OTHER;
            case 0xA0: return (len >= 26) ? IDS_FRAME_DISASSOC : IDS_FRAME_OTHER;
            default: return IDS_FRAME_OTHER;
        }
    }

    if (type == 0x08) return IDS_FRAME_DATA;

    return IDS_FRAME_OTHER;
}

// Parsed information from a passive 802.11 beacon frame.
struct IdsBeaconInfo {
    uint8_t bssid[6];
    uint8_t channel;
    uint8_t encrypted; // capability "privacy" bit
    uint8_t ssidLen;
    char    ssid[33];
};

inline bool idsIsHiddenSsid(const char* ssid, uint8_t len) {
    if ((ssid == NULL) || (len == 0)) return true;

    // some APs hide the SSID using all-zero bytes instead of zero length
    for (uint8_t i = 0; i < len; i++) {
        if (ssid[i] != '\0') return false;
    }
    return true;
}

// Parse beacon fixed parameters (offset 36) and bounded information elements.
// Keeps the BSSID, channel (DS parameter set), privacy bit and SSID; no heap, safe on truncated frames.
inline bool idsParseBeacon(const uint8_t* buf, uint16_t len, IdsBeaconInfo* out) {
    if ((buf == NULL) || (out == NULL) || (len < 36)) return false;
    if (idsClassifyFrame(buf, len) != IDS_FRAME_BEACON) return false;

    memset(out, 0, sizeof(IdsBeaconInfo));
    memcpy(out->bssid, &buf[16], 6);
    out->encrypted = (buf[34] & 0x10) ? 1 : 0;
    out->channel   = 0;

    uint16_t pos = 36;

    while ((uint16_t)(pos + 2) <= len) {
        uint8_t tag    = buf[pos];
        uint8_t tagLen = buf[pos + 1];

        if ((uint32_t)pos + 2 + tagLen > len) break;

        const uint8_t* data = &buf[pos + 2];

        if ((tag == 0) && (tagLen <= 32)) {
            out->ssidLen = tagLen;
            memcpy(out->ssid, data, tagLen);
            out->ssid[tagLen] = '\0';
        } else if ((tag == 3) && (tagLen == 1)) {
            out->channel = data[0];
        }

        pos += 2 + tagLen;
    }

    return true;
}

inline bool idsIsBroadcastMac(const uint8_t mac[6]) {
    if (mac == NULL) return false;

    for (uint8_t i = 0; i < 6; i++) {
        if (mac[i] != 0xFF) return false;
    }
    return true;
}

inline uint16_t idsDeauthReason(const uint8_t* buf, uint16_t len) {
    if ((buf == NULL) || (len < 26)) return 0;
    return (uint16_t)buf[24] | ((uint16_t)buf[25] << 8);
}

// Convert a raw frame count measured over dtMs into a per-second rate.
// Guards against zero/very small intervals and saturates at 65535.
inline uint16_t idsScaleRate(uint16_t count, uint32_t dtMs) {
    if ((count == 0) || (dtMs == 0)) return 0;
    if (dtMs < 100) dtMs = 100; // avoid huge spikes from tiny intervals

    uint32_t rate = ((uint32_t)count * 1000UL) / dtMs;
    return (rate > 0xFFFF) ? 0xFFFF : (uint16_t)rate;
}

// Which detector type gets the alert latch when several floods happen in the same window.
// Deauth is the strongest signal, then evil twin, then beacon/probe floods.
enum IdsAlertKind : uint8_t {
    IDS_ALERT_NONE = 0,
    IDS_ALERT_PROBE,
    IDS_ALERT_BEACON,
    IDS_ALERT_EVILTWIN,
    IDS_ALERT_DEAUTH,
    IDS_ALERT_KIND_COUNT
};

inline uint8_t idsHigherPriority(uint8_t a, uint8_t b) {
    return (a >= b) ? a : b;
}

inline bool idsIsFlood(uint16_t framesThisSecond, uint16_t threshold) {
    // a threshold of 0 disables the detector instead of flagging every frame
    return (threshold > 0) && (framesThisSecond >= threshold);
}

// Hysteresis for flood detection: enter when rate reaches enterThreshold, stay active
// until the rate drops to exitThreshold or below (prevents flapping around a threshold).
inline bool idsFloodHysteresis(bool active, uint16_t rate, uint16_t enterThreshold, uint16_t exitThreshold) {
    if (enterThreshold == 0) return false;
    if (rate >= enterThreshold) return true;
    if (active && (rate > exitThreshold)) return true;
    return false;
}

inline bool idsIsDeauthFlood(uint16_t deauthsThisSecond, uint16_t threshold) {
    return idsIsFlood(deauthsThisSecond, threshold);
}

inline bool idsIsBeaconFlood(uint16_t beaconsThisSecond, uint16_t threshold) {
    return idsIsFlood(beaconsThisSecond, threshold);
}

inline bool idsIsProbeFlood(uint16_t probesThisSecond, uint16_t threshold) {
    return idsIsFlood(probesThisSecond, threshold);
}

inline bool idsLooksLikeEvilTwin(const char* ssidA, const uint8_t macA[6], const char* ssidB, const uint8_t macB[6]) {
    // same (non-empty) SSID broadcast from two different BSSIDs = classic rogue AP / evil twin
    if ((ssidA == NULL) || (ssidB == NULL) || (macA == NULL) || (macB == NULL)) return false;
    if ((ssidA[0] == '\0') || (ssidB[0] == '\0')) return false;
    if (strcmp(ssidA, ssidB) != 0) return false;
    return memcmp(macA, macB, 6) != 0;
}



inline const char* idsAlertKindName(uint8_t kind) {
    switch (kind) {
        case IDS_ALERT_PROBE:    return "probe";
        case IDS_ALERT_BEACON:   return "beacon";
        case IDS_ALERT_EVILTWIN: return "evil_twin";
        case IDS_ALERT_DEAUTH:   return "deauth";
        default:                 return "none";
    }
}

// Decide whether an alert should be suppressed as a repeat of the currently
// latched alert. Flood messages include the current frame rate, so comparing
// message strings does not work: a fluctuating rate produced a "new" alert
// every second and inflated the alert counter. Compare the alert kind instead
// for floods, and keep comparing full messages for distinct evil-twin pairs.
inline bool idsShouldSuppressAlert(bool latched, uint8_t lastKind, uint8_t newKind,
                                   const char* lastMsg, const char* newMsg,
                                   uint32_t elapsedMs, uint32_t repeatMs) {
    if (!latched) return false;
    if (lastKind != newKind) return false;
    if (newKind == IDS_ALERT_EVILTWIN) {
        if ((lastMsg == NULL) || (newMsg == NULL)) return false;
        if (strcmp(lastMsg, newMsg) != 0) return false;
    }
    return elapsedMs < repeatMs;
}

// Copy untrusted text (SSIDs etc.) into a fixed buffer so it can safely be used in
// logs, JSON and display messages: printable ASCII only, control chars replaced.
inline void idsSanitize(const char* in, char* out, size_t outSize) {
    if ((out == NULL) || (outSize == 0)) return;

    if (in == NULL) {
        out[0] = '\0';
        return;
    }

    size_t i = 0;

    for (; (in[i] != '\0') && (i + 1 < outSize); i++) {
        unsigned char c = (unsigned char)in[i];
        out[i] = ((c >= 0x20) && (c <= 0x7E)) ? (char)c : '?';
    }
    out[i] = '\0';
}
