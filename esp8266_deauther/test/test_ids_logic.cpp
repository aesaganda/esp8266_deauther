/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Self-check for the IDS decision logic in ../IDSLogic.h.
// No Arduino toolchain needed - plain host build:
//   g++ -std=c++11 -Wall -Wextra test_ids_logic.cpp -o test_ids_logic && ./test_ids_logic

#include "../IDSLogic.h"
#include <cassert>
#include <cstdio>

int main() {
    // ---- deauth flood ----
    assert(!idsIsDeauthFlood(0, 10));
    assert(!idsIsDeauthFlood(9, 10));
    assert(idsIsDeauthFlood(10, 10));  // right at the threshold counts as a flood
    assert(idsIsDeauthFlood(500, 10));

    // ---- beacon / probe flood ----
    assert(!idsIsBeaconFlood(99, 100));
    assert(idsIsBeaconFlood(100, 100));
    assert(!idsIsProbeFlood(49, 50));
    assert(idsIsProbeFlood(50, 50));

    // a threshold of 0 must disable detection rather than flag everything
    assert(!idsIsFlood(0, 0));
    assert(!idsIsFlood(500, 0));
    assert(!idsIsDeauthFlood(500, 0));
    assert(!idsIsBeaconFlood(500, 0));
    assert(!idsIsProbeFlood(500, 0));

    // ---- evil twin ----
    const uint8_t macA[6] = { 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA };
    const uint8_t macB[6] = { 0xBB, 0xBB, 0xBB, 0xBB, 0xBB, 0xBB };

    // same SSID, different BSSID -> flag it
    assert(idsLooksLikeEvilTwin("CoffeeShop_WiFi", macA, "CoffeeShop_WiFi", macB));

    // same SSID, same BSSID (just re-seen) -> not a twin
    assert(!idsLooksLikeEvilTwin("CoffeeShop_WiFi", macA, "CoffeeShop_WiFi", macA));

    // different SSIDs -> unrelated APs, not a twin
    assert(!idsLooksLikeEvilTwin("CoffeeShop_WiFi", macA, "HomeNetwork", macB));

    // empty SSID (hidden AP) must never trigger a false positive
    assert(!idsLooksLikeEvilTwin("", macA, "", macB));
    assert(!idsLooksLikeEvilTwin("", macA, "CoffeeShop_WiFi", macB));
    assert(!idsLooksLikeEvilTwin("CoffeeShop_WiFi", macA, "", macB));

    // NULL inputs must never crash the pure helper
    assert(!idsLooksLikeEvilTwin(NULL, macA, "x", macB));
    assert(!idsLooksLikeEvilTwin("x", NULL, "x", macB));

    // ---- sanitizer (untrusted SSIDs / JSON / log lines) ----
    char clean[8];
    idsSanitize("AB\nC\t\"D", clean, sizeof(clean));
    assert(clean[0] == 'A' && clean[1] == 'B' && clean[2] == '?' && clean[3] == 'C' &&
           clean[4] == '?' && clean[5] == '"' && clean[6] == 'D' && clean[7] == '\0');
    idsSanitize(NULL, clean, sizeof(clean));
    assert(clean[0] == '\0');

    char tiny[4];
    idsSanitize("ABCDEF", tiny, sizeof(tiny));
    assert(tiny[3] == '\0');

    // ---- frame classification (802.11 frame control at offset 12) ----
    uint8_t frame[40] = { 0 };
    assert(idsClassifyFrame(NULL, 0) == IDS_FRAME_OTHER);
    assert(idsClassifyFrame(frame, 23) == IDS_FRAME_OTHER); // shorter than MAC header

    frame[12] = 0x80; // beacon
    assert(idsClassifyFrame(frame, 24) == IDS_FRAME_BEACON);

    frame[12] = 0x40; // probe request
    assert(idsClassifyFrame(frame, 24) == IDS_FRAME_PROBE_REQ);

    frame[12] = 0x50; // probe response (must not be treated as probe request flood)
    assert(idsClassifyFrame(frame, 24) == IDS_FRAME_PROBE_RESP);

    frame[12] = 0xc0; // deauth needs reason code bytes 24..25
    assert(idsClassifyFrame(frame, 24) == IDS_FRAME_OTHER);
    assert(idsClassifyFrame(frame, 25) == IDS_FRAME_OTHER);
    assert(idsClassifyFrame(frame, 26) == IDS_FRAME_DEAUTH);
    assert(idsClassifyFrame(frame, 30) == IDS_FRAME_DEAUTH); // with FCS

    frame[12] = 0xa0; // disassociation
    assert(idsClassifyFrame(frame, 25) == IDS_FRAME_OTHER);
    assert(idsClassifyFrame(frame, 26) == IDS_FRAME_DISASSOC);

    frame[12] = 0x08; // data frame
    assert(idsClassifyFrame(frame, 24) == IDS_FRAME_DATA);
    frame[12] = 0x88; // QoS data frame
    assert(idsClassifyFrame(frame, 24) == IDS_FRAME_DATA);
    frame[12] = 0x01; // control/unknown
    assert(idsClassifyFrame(frame, 24) == IDS_FRAME_OTHER);

    // reason code extraction (little endian, only with complete body)
    frame[24] = 0x07;
    frame[25] = 0x00;
    assert(idsDeauthReason(frame, 26) == 7);
    assert(idsDeauthReason(frame, 25) == 0);
    assert(idsDeauthReason(NULL, 26) == 0);

    const uint8_t bcast[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    const uint8_t unicast[6] = { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55 };
    assert(idsIsBroadcastMac(bcast));
    assert(!idsIsBroadcastMac(unicast));
    assert(!idsIsBroadcastMac(NULL));

    // ---- passive beacon parsing (evil twin observation) ----
    uint8_t beacon[80] = { 0 };
    beacon[12] = 0x80; // beacon frame
    const uint8_t bssid[6] = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
    memcpy(&beacon[16], bssid, 6);
    beacon[34] = 0x10; // privacy bit -> encrypted
    uint16_t pos = 36;
    beacon[pos++] = 0; // SSID IE
    beacon[pos++] = 7;
    memcpy(&beacon[pos], "MyWiFi!", 7);
    pos += 7;
    beacon[pos++] = 3; // DS parameter set (channel)
    beacon[pos++] = 1;
    beacon[pos++] = 6;

    IdsBeaconInfo info;
    assert(idsParseBeacon(beacon, 35, &info) == false);      // shorter than fixed beacon header
    assert(idsParseBeacon(beacon, pos, &info) == true);
    assert(memcmp(info.bssid, bssid, 6) == 0);
    assert(info.ssidLen == 7 && strcmp(info.ssid, "MyWiFi!") == 0);
    assert(info.channel == 6);
    assert(info.encrypted == 1);

    // a truncated trailing IE must be ignored safely
    uint8_t truncated[80] = { 0 };
    memcpy(truncated, beacon, pos);
    truncated[pos]     = 48; // RSN IE tag with a length larger than the remaining bytes
    truncated[pos + 1] = 20;
    assert(idsParseBeacon(truncated, pos + 2, &info) == true);
    assert(strcmp(info.ssid, "MyWiFi!") == 0);

    // non-beacon frames must be rejected
    beacon[12] = 0x40;
    assert(idsParseBeacon(beacon, pos, &info) == false);

    // hidden SSIDs: zero length, all-zero bytes, NULL
    assert(idsIsHiddenSsid("", 0));
    assert(idsIsHiddenSsid("\0\0\0", 3));
    assert(!idsIsHiddenSsid("Visible", 7));
    assert(idsIsHiddenSsid(NULL, 4));

    // ---- rate normalization (loop jitter / delayed updates) ----
    assert(idsScaleRate(0, 1000) == 0);
    assert(idsScaleRate(50, 0) == 0);
    assert(idsScaleRate(50, 1000) == 50);
    assert(idsScaleRate(50, 2000) == 25);   // measured over 2s -> 25/s, not 50/s
    assert(idsScaleRate(50, 500) == 100);   // measured over 0.5s -> 100/s
    assert(idsScaleRate(1, 10) == 10);      // tiny interval is clamped to 100ms
    assert(idsScaleRate(65535, 100) == 65535); // saturates, no overflow

    // ---- flood hysteresis ----
    assert(!idsFloodHysteresis(false, 9, 10, 5));
    assert(idsFloodHysteresis(false, 10, 10, 5));
    assert(idsFloodHysteresis(true, 7, 10, 5));   // still above exit -> stays active
    assert(!idsFloodHysteresis(true, 5, 10, 5));  // at exit threshold -> clears
    assert(!idsFloodHysteresis(true, 0, 10, 5));
    assert(!idsFloodHysteresis(true, 100, 0, 0)); // threshold 0 disables detector
    assert(!idsFloodHysteresis(false, 0, 10, 5));

    // ---- alert priority when several floods happen in one window ----
    assert(idsHigherPriority(IDS_ALERT_NONE, IDS_ALERT_DEAUTH) == IDS_ALERT_DEAUTH);
    assert(idsHigherPriority(IDS_ALERT_DEAUTH, IDS_ALERT_BEACON) == IDS_ALERT_DEAUTH);
    assert(idsHigherPriority(IDS_ALERT_BEACON, IDS_ALERT_PROBE) == IDS_ALERT_BEACON);
    assert(idsHigherPriority(IDS_ALERT_EVILTWIN, IDS_ALERT_DEAUTH) == IDS_ALERT_DEAUTH);
    assert(idsHigherPriority(IDS_ALERT_BEACON, IDS_ALERT_EVILTWIN) == IDS_ALERT_EVILTWIN);



    // ---- alert kind names (used by /ids.json) ----
    assert(strcmp(idsAlertKindName(IDS_ALERT_NONE), "none") == 0);
    assert(strcmp(idsAlertKindName(IDS_ALERT_DEAUTH), "deauth") == 0);
    assert(strcmp(idsAlertKindName(IDS_ALERT_BEACON), "beacon") == 0);
    assert(strcmp(idsAlertKindName(IDS_ALERT_PROBE), "probe") == 0);
    assert(strcmp(idsAlertKindName(IDS_ALERT_EVILTWIN), "evil_twin") == 0);
    assert(strcmp(idsAlertKindName(255), "none") == 0);

    // ---- alert deduplication ----
    // same flood kind: suppressed while within the repeat window even when the
    // reported frame rate (and therefore the message text) changes
    assert(!idsShouldSuppressAlert(false, IDS_ALERT_NONE, IDS_ALERT_DEAUTH, "", "Deauth flood detected! 20 frames/s", 0, 30000));
    assert(idsShouldSuppressAlert(true, IDS_ALERT_DEAUTH, IDS_ALERT_DEAUTH,
                                 "Deauth flood detected! 20 frames/s", "Deauth flood detected! 21 frames/s", 1000, 30000));
    assert(!idsShouldSuppressAlert(true, IDS_ALERT_DEAUTH, IDS_ALERT_DEAUTH,
                                  "Deauth flood detected! 20 frames/s", "Deauth flood detected! 21 frames/s", 30000, 30000));
    assert(!idsShouldSuppressAlert(true, IDS_ALERT_DEAUTH, IDS_ALERT_BEACON,
                                  "Deauth flood detected!", "Beacon flood detected!", 1000, 30000));
    // distinct evil-twin findings are separate alerts, identical ones are not
    assert(idsShouldSuppressAlert(true, IDS_ALERT_EVILTWIN, IDS_ALERT_EVILTWIN,
                                 "Possible evil twin: A and B", "Possible evil twin: A and B", 1000, 30000));
    assert(!idsShouldSuppressAlert(true, IDS_ALERT_EVILTWIN, IDS_ALERT_EVILTWIN,
                                  "Possible evil twin: A and B", "Possible evil twin: A and C", 1000, 30000));
    assert(!idsShouldSuppressAlert(true, IDS_ALERT_EVILTWIN, IDS_ALERT_EVILTWIN,
                                  "Possible evil twin: A and B", "Possible evil twin: A and B", 30000, 30000));
    // missing messages must not crash / must not be treated as identical
    assert(!idsShouldSuppressAlert(true, IDS_ALERT_EVILTWIN, IDS_ALERT_EVILTWIN, NULL, "x", 0, 30000));
    // repeat interval 0 never suppresses
    assert(!idsShouldSuppressAlert(true, IDS_ALERT_DEAUTH, IDS_ALERT_DEAUTH, "a", "b", 0, 0));

    printf("test_ids_logic: all assertions passed\n");
    return 0;
}
