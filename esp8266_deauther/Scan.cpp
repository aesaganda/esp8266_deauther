/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

#include "Scan.h"

#include "settings.h"
#include "wifi.h"
#include "Attack.h"
#include "Radio.h"

extern Attack attack;

Scan::Scan() {}

void Scan::sniffer(uint8_t* buf, uint16_t len) {
    if (!isSniffing()) return;

    if (len < 24) return; // not even a valid 802.11 MAC header

    if (packets < 0xFFFF) packets++;

    uint8_t ch = wifi_channel;
    if ((ch < 1) || (ch > 14)) ch = 1;

    // classify once; only probe REQUESTS count as probe floods (responses are AP traffic)
    switch (idsClassifyFrame(buf, len)) {
        case IDS_FRAME_DEAUTH:
        case IDS_FRAME_DISASSOC:
            if (tmpDeauths < 0xFFFF) tmpDeauths++;
            if (chDeauths[ch] < 0xFFFF) chDeauths[ch]++;
            return;

        case IDS_FRAME_BEACON: {
            if (tmpBeacons < 0xFFFF) tmpBeacons++;
            if (chBeacons[ch] < 0xFFFF) chBeacons[ch]++;

            // passive AP observation for evil-twin detection (bounded parse, no heap)
            IdsBeaconInfo info;

            if (idsParseBeacon(buf, len, &info)) {
                uint8_t next = (beaconQueueTail + 1) % SNIFF_BEACON_QUEUE_SIZE;

                if (next != beaconQueueHead) {
                    beaconQueue[beaconQueueTail] = info;
                    beaconQueueTail              = next;
                }
            }
            return;
        }

        case IDS_FRAME_PROBE_REQ:
            if (tmpProbes < 0xFFFF) tmpProbes++;
            if (chProbes[ch] < 0xFFFF) chProbes[ch]++;
            return;

        case IDS_FRAME_PROBE_RESP:
            return;

        case IDS_FRAME_DATA:
            break;

        default:
            return;
    }

    // data frame path needs both full MAC addresses (offset 16..27)
    if (len < 28) return;

    // only allow data frames
    // if(buf[12] != 0x08 && buf[12] != 0x88) return;

    uint8_t* macTo   = &buf[16];
    uint8_t* macFrom = &buf[22];

    if (macBroadcast(macTo) || macBroadcast(macFrom) || !macValid(macTo) || !macValid(macFrom) || macMulticast(macTo) ||
        macMulticast(macFrom)) return;

    // queue the MAC pair for the main loop; never touch Stations/SimpleList/heap from the RX callback
    uint8_t next = (sniffQueueTail + 1) % SNIFF_QUEUE_SIZE;

    if (next != sniffQueueHead) {
        memcpy(sniffQueue[sniffQueueTail].a, macTo, 6);
        memcpy(sniffQueue[sniffQueueTail].b, macFrom, 6);
        sniffQueueTail = next;
    }
}

void Scan::processSniffQueue() {
    while (beaconQueueHead != beaconQueueTail) {
        IdsBeaconInfo beacon = beaconQueue[beaconQueueHead];
        beaconQueueHead      = (beaconQueueHead + 1) % SNIFF_BEACON_QUEUE_SIZE;
        ids.onBeacon(beacon);
    }

    while (sniffQueueHead != sniffQueueTail) {
        SniffMacPair pair = sniffQueue[sniffQueueHead];
        sniffQueueHead    = (sniffQueueHead + 1) % SNIFF_QUEUE_SIZE;

        int accesspointNum = findAccesspoint(pair.a);

        if (accesspointNum >= 0) {
            stations.add(pair.b, accesspoints.getID(accesspointNum));
        } else {
            accesspointNum = findAccesspoint(pair.b);

            if (accesspointNum >= 0) {
                stations.add(pair.a, accesspoints.getID(accesspointNum));
            }
        }
    }
}

int Scan::findAccesspoint(uint8_t* mac) {
    for (int i = 0; i < accesspoints.count(); i++) {
        if (memcmp(accesspoints.getMac(i), mac, 6) == 0) return i;
    }
    return -1;
}

void Scan::start(uint8_t mode) {
    start(mode, sniffTime, scan_continue_mode, continueTime, channelHop, wifi_channel);
}

void Scan::start(uint8_t mode, uint32_t time, uint8_t nextmode, uint32_t continueTime, bool channelHop,
                 uint8_t channel) {
    if (mode != SCAN_MODE_OFF) stop();

    // scanning and transmitting at the same time fight over the radio: stop any running attack
    if ((mode != SCAN_MODE_OFF) && attack.isRunning()) attack.stop();

    setWifiChannel(channel, true);
    Scan::continueStartTime  = currentTime;
    Scan::snifferPacketTime  = continueStartTime;
    Scan::snifferOutputTime  = continueStartTime;
    Scan::continueTime       = continueTime;
    Scan::sniffTime          = time;
    Scan::channelHop         = channelHop;
    Scan::scanMode           = mode;
    Scan::scan_continue_mode = nextmode;

    if ((sniffTime > 0) && (sniffTime < 1000)) sniffTime = 1000;

    // Serial.printf("mode: %u, time: %u, continue-mode: %u, continueTime: %u, channelHop: %u, channel: %u\r\n", mode,
    // time, scan_continue_mode, continueTime, channelHop, channel);

    /* AP Scan */
    if ((mode == SCAN_MODE_APS) || (mode == SCAN_MODE_ALL)) {
        // remove old results
        accesspoints.removeAll();
        stations.removeAll();
        // start AP scan
        prntln(SC_START_AP);
        snifferStartTime = currentTime; // used as AP scan timeout reference
        WiFi.scanNetworks(true, true);
    }

    /* Station Scan */
    else if (mode == SCAN_MODE_STATIONS) {
        // start station scan
        if (accesspoints.count() < 1) {
            start(SCAN_MODE_ALL);
            // Serial.println(str(SC_ERROR_NO_AP));
            return;
        }
        snifferStartTime = currentTime;
        deauths          = 0;
        beacons          = 0;
        probes           = 0;
        tmpDeauths       = 0;
        tmpBeacons       = 0;
        tmpProbes        = 0;
        packets          = 0;
        snifferPacketTime  = currentTime;
        snifferOutputTime  = currentTime;
        snifferChannelTime = currentTime;
        sniffQueueHead     = 0;
        sniffQueueTail     = 0;
        beaconQueueHead    = 0;
        beaconQueueTail    = 0;
        resetChannelStats();
        prnt(SC_START_CLIENT);

        if (sniffTime > 0) prnt(String(sniffTime / 1000) + S);
        else prnt(SC_INFINITELY);

        if (!channelHop) {
            prnt(SC_ON_CHANNEL);
            prnt(wifi_channel);
        }
        prntln();

        // enable sniffer
        radio::enterMonitor();
    }

    else if (mode == SCAN_MODE_SNIFFER) {
        deauths          = 0;
        beacons          = 0;
        probes           = 0;
        tmpDeauths       = 0;
        tmpBeacons       = 0;
        tmpProbes        = 0;
        packets          = 0;
        snifferStartTime   = currentTime;
        snifferPacketTime  = currentTime;
        snifferOutputTime  = currentTime;
        snifferChannelTime = currentTime;
        sniffQueueHead     = 0;
        sniffQueueTail     = 0;
        beaconQueueHead    = 0;
        beaconQueueTail    = 0;
        resetChannelStats();
        prnt(SS_START_SNIFFER);

        if (sniffTime > 0) prnt(String(sniffTime / 1000) + S);
        else prnt(SC_INFINITELY);
        prnt(SC_ON_CHANNEL);
        prntln(channelHop ? str(SC_ONE_TO) + (String)14 : (String)wifi_channel);

        // enable sniffer
        radio::enterMonitor();
    }

    /* Stop scan */
    else if (mode == SCAN_MODE_OFF) {
        if (radio::isMonitoring()) radio::leaveMonitor();
        prntln(SC_STOPPED);
        save(false);

        if (scan_continue_mode != SCAN_MODE_OFF) {
            prnt(SC_RESTART);
            prnt(int(continueTime / 1000));
            prntln(SC_CONTINUE);
        }
    }

    /* ERROR */
    else {
        prnt(SC_ERROR_MODE);
        prntln(mode);
        return;
    }
}

void Scan::update() {
    if (scanMode == SCAN_MODE_OFF) {
        // restart scan if it is continuous
        if (scan_continue_mode != SCAN_MODE_OFF) {
            if (currentTime - continueStartTime > continueTime) start(scan_continue_mode);
        }
        return;
    }

    // sniffer
    if (isSniffing()) {
        processSniffQueue();

        // update packet list every 1s
        if (currentTime - snifferPacketTime > 1000) {
            uint32_t elapsedMs = currentTime - snifferPacketTime; // actual interval (loop can lag behind 1s)
            snifferPacketTime  = currentTime;

            accumulateDwell();

            // snapshot and reset shared counters atomically with respect to the RX callback
            uint16_t pktsSnapshot;
            uint16_t chD[SNIFF_CHANNELS];
            uint16_t chB[SNIFF_CHANNELS];
            uint16_t chP[SNIFF_CHANNELS];

            noInterrupts();
            deauths      = tmpDeauths;
            beacons      = tmpBeacons;
            probes       = tmpProbes;
            tmpDeauths   = 0;
            tmpBeacons   = 0;
            tmpProbes    = 0;
            pktsSnapshot = packets;
            packets      = 0;

            for (uint8_t ch = 1; ch <= 14; ch++) {
                chD[ch]      = chDeauths[ch];
                chB[ch]      = chBeacons[ch];
                chP[ch]      = chProbes[ch];
                chDeauths[ch] = 0;
                chBeacons[ch] = 0;
                chProbes[ch]  = 0;
            }
            interrupts();

            packetHistory[packetHistoryHead] = pktsSnapshot;
            packetHistoryHead                = (packetHistoryHead + 1) % SCAN_PACKET_LIST_SIZE;
            if (packetHistoryCount < SCAN_PACKET_LIST_SIZE) packetHistoryCount++;

            // report the highest per-channel rate (normalized by the dwell time on that channel),
            // so a flood on one channel isn't diluted by hopping across 14 channels
            uint16_t deauthRate = 0;
            uint16_t beaconRate = 0;
            uint16_t probeRate  = 0;
            bool     haveDwell  = false;

            for (uint8_t ch = 1; ch <= 14; ch++) {
                if (chDwell[ch] >= 100) {
                    haveDwell = true;

                    uint16_t r = idsScaleRate(chD[ch], chDwell[ch]);
                    if (r > deauthRate) deauthRate = r;

                    r = idsScaleRate(chB[ch], chDwell[ch]);
                    if (r > beaconRate) beaconRate = r;

                    r = idsScaleRate(chP[ch], chDwell[ch]);
                    if (r > probeRate) probeRate = r;
                }

                chDwell[ch] = 0;
            }
            chDwellStart = currentTime;

            if (!haveDwell) {
                // fallback (e.g. channel changed right before the tick): wall-clock normalized totals
                deauthRate = idsScaleRate(deauths, elapsedMs);
                beaconRate = idsScaleRate(beacons, elapsedMs);
                probeRate  = idsScaleRate(probes, elapsedMs);
            }

            ids.onFrameCounts(deauthRate, beaconRate, probeRate);
        }

        // print status every 3s
        if (currentTime - snifferOutputTime > 3000) {
            char s[100];

            if (sniffTime > 0) {
                sprintf(s, str(SC_OUTPUT_A).c_str(), getPercentage(), packets, stations.count(), deauths);
            } else {
                sprintf(s, str(SC_OUTPUT_B).c_str(), packets, stations.count(), deauths);
            }
            prnt(String(s));
            snifferOutputTime = currentTime;
        }

        // channel hopping
        if (channelHop && (currentTime - snifferChannelTime > settings::getSnifferSettings().channel_time)) {
            snifferChannelTime = currentTime;

            if (scanMode == SCAN_MODE_STATIONS) nextChannel();  // go to next channel an AP is on
            else setChannel(wifi_channel + 1);                  // go to next channel
        }
    }

    // APs
    if ((scanMode == SCAN_MODE_APS) || (scanMode == SCAN_MODE_ALL)) {
        int16_t results = WiFi.scanComplete();

        if (results >= 0) {
            for (int16_t i = 0; i < results && i < 256; i++) {
                if (channelHop || (WiFi.channel(i) == wifi_channel)) accesspoints.add(i, false);
            }
            accesspoints.sort();
            accesspoints.printAll();

            if (scanMode == SCAN_MODE_ALL) {
                delay(30);
                start(SCAN_MODE_STATIONS);
            }
            else start(SCAN_MODE_OFF);
        } else if ((results < -1) || ((currentTime - snifferStartTime) > 30000)) {
            // scan failed or timed out: never leave scanMode wedged (would block web/attack forever)
            prnt(SC_ERROR_MODE);
            prntln(results);
            start(SCAN_MODE_OFF);
        }
    }

    // Stations
    else if ((sniffTime > 0) && ((uint32_t)(currentTime - snifferStartTime) >= sniffTime)) {
        if (radio::isMonitoring()) radio::leaveMonitor();

        if (scanMode == SCAN_MODE_STATIONS) {
            stations.sort();
            stations.printAll();
        }
        start(SCAN_MODE_OFF);
    }
}

void Scan::setup() {
    save(true);
}

void Scan::stop() {
    scan_continue_mode = SCAN_MODE_OFF;

    // avoid spurious "stopped", flash writes and AP resume when already idle
    if (scanMode != SCAN_MODE_OFF) start(SCAN_MODE_OFF);
}

void Scan::resetChannelStats() {
    for (uint8_t ch = 0; ch < SNIFF_CHANNELS; ch++) {
        chDeauths[ch] = 0;
        chBeacons[ch] = 0;
        chProbes[ch]  = 0;
        chDwell[ch]   = 0;
    }
    chDwellStart = currentTime;
}

void Scan::accumulateDwell() {
    uint8_t ch = wifi_channel;
    if ((ch < 1) || (ch > 14)) return;

    uint32_t elapsed = currentTime - chDwellStart;
    chDwellStart     = currentTime;

    if (chDwell[ch] < 0xFFFFFFFFUL - elapsed) chDwell[ch] += elapsed;
}

void Scan::setChannel(uint8_t ch) {
    if (ch > 14) ch = 1;
    else if (ch < 1) ch = 14;

    // while sniffing the promiscuous callback is active already: just retune the radio.
    // toggling promiscuous mode off/on on every 200ms hop drops frames and races the RX callback.
    if (isSniffing()) {
        accumulateDwell(); // account the time spent on the old channel
        setWifiChannel(ch, true);
        chDwellStart = currentTime;
        return;
    }

    wifi_promiscuous_enable(0);
    setWifiChannel(ch, true);
    wifi_promiscuous_enable(1);
}

void Scan::nextChannel() {
    if (accesspoints.count() > 1) {
        uint8_t ch = wifi_channel;

        for (uint8_t tries = 0; tries < 14; tries++) {
            ch++;

            if (ch > 14) ch = 1;

            if (apWithChannel(ch)) {
                setChannel(ch);
                return;
            }
        }
    }
}

bool Scan::apWithChannel(uint8_t ch) {
    for (int i = 0; i < accesspoints.count(); i++)
        if (accesspoints.getCh(i) == ch) return true;

    return false;
}

void Scan::save(bool force, String filePath) {
    String tmp = FILE_PATH;

    FILE_PATH = filePath;
    save(force);
    FILE_PATH = tmp;
}

void Scan::save(bool force) {
    if (!(accesspoints.changed || stations.changed) && !force) return;

    // Accesspoints
    String buf = String(OPEN_CURLY_BRACKET) + String(DOUBLEQUOTES) + str(SC_JSON_APS) + String(DOUBLEQUOTES) + String(
        DOUBLEPOINT) + String(OPEN_BRACKET); // {"aps":[

    if (!writeFile(FILE_PATH, buf)) {        // overwrite old file
        prnt(F_ERROR_SAVING);
        prntln(FILE_PATH);
        return;
    }

    buf = String(); // clear buffer
    uint32_t apCount = accesspoints.count();

    for (uint32_t i = 0; i < apCount; i++) {
        buf += String(OPEN_BRACKET) + String(DOUBLEQUOTES) + escape(accesspoints.getSSID(i)) + String(DOUBLEQUOTES) +
               String(COMMA);                                                                                    // ["ssid",
        buf += String(DOUBLEQUOTES) + escape(accesspoints.getNameStr(i)) + String(DOUBLEQUOTES) + String(COMMA); // "name",
        buf += String(accesspoints.getCh(i)) + String(COMMA);                                                    // 1,
        buf += String(accesspoints.getRSSI(i)) + String(COMMA);                                                  // -30,
        buf += String(DOUBLEQUOTES) + accesspoints.getEncStr(i) + String(DOUBLEQUOTES) + String(COMMA);          // "wpa2",
        buf += String(DOUBLEQUOTES) + accesspoints.getMacStr(i) + String(DOUBLEQUOTES) + String(COMMA);          // "00:11:22:00:11:22",
        buf += String(DOUBLEQUOTES) + accesspoints.getVendorStr(i) + String(DOUBLEQUOTES) + String(COMMA);       // "vendor",
        buf += b2s(accesspoints.getSelected(i)) + String(CLOSE_BRACKET);                                         // false]

        if (i < apCount - 1) buf += String(COMMA);                                                               // ,

        if (buf.length() >= 1024) {
            if (!appendFile(FILE_PATH, buf)) {
                prnt(F_ERROR_SAVING);
                prntln(FILE_PATH);
                return;
            }

            buf = String(); // clear buffer
        }
    }

    // Stations
    buf += String(CLOSE_BRACKET) + String(COMMA) + String(DOUBLEQUOTES) + str(SC_JSON_STATIONS) + String(DOUBLEQUOTES) +
           String(DOUBLEPOINT) + String(OPEN_BRACKET); // ],"stations":[;
    uint32_t stationCount = stations.count();

    for (uint32_t i = 0; i < stationCount; i++) {
        buf += String(OPEN_BRACKET) + String(DOUBLEQUOTES) + stations.getMacStr(i) + String(DOUBLEQUOTES) +
               String(COMMA);                                                                          // ["00:11:22:00:11:22",
        buf += String(stations.getCh(i)) + String(COMMA);                                              // 1,
        buf += String(DOUBLEQUOTES) + stations.getNameStr(i) + String(DOUBLEQUOTES) + String(COMMA);   // "name",
        buf += String(DOUBLEQUOTES) + stations.getVendorStr(i) + String(DOUBLEQUOTES) + String(COMMA); // "vendor",
        buf += String(*stations.getPkts(i)) + String(COMMA);                                           // 123,
        buf += String(stations.getAP(i)) + String(COMMA);                                              // 0,
        buf += String(DOUBLEQUOTES) + stations.getTimeStr(i) + String(DOUBLEQUOTES) + String(COMMA);   // "<1min",
        buf += b2s(stations.getSelected(i)) + String(CLOSE_BRACKET);                                   // false]

        if (i < stationCount - 1) buf += String(COMMA);                                                // ,

        if (buf.length() >= 1024) {
            if (!appendFile(FILE_PATH, buf)) {
                prnt(F_ERROR_SAVING);
                prntln(FILE_PATH);
                return;
            }

            buf = String(); // clear buffer
        }
    }

    buf += String(CLOSE_BRACKET) + String(CLOSE_CURLY_BRACKET); // ]}

    if (!appendFile(FILE_PATH, buf)) {
        prnt(F_ERROR_SAVING);
        prntln(FILE_PATH);
        return;
    }

    accesspoints.changed = false;
    stations.changed     = false;
    prnt(SC_SAVED_IN);
    prntln(FILE_PATH);
}

uint32_t Scan::countSelected() {
    return accesspoints.selected() + stations.selected() + names.selected();
}

uint32_t Scan::countAll() {
    return accesspoints.count() + stations.count() + names.count();
}

bool Scan::isScanning() {
    return scanMode != SCAN_MODE_OFF;
}

bool Scan::isSniffing() {
    return scanMode == SCAN_MODE_STATIONS || scanMode == SCAN_MODE_SNIFFER;
}

uint8_t Scan::getPercentage() {
    if (!isSniffing() || (sniffTime < 100)) return 0;

    uint32_t percentage = (currentTime - snifferStartTime) / (sniffTime / 100);

    if (percentage > 100) return 100;

    return (uint8_t)percentage;
}

void Scan::selectAll() {
    accesspoints.selectAll();
    stations.selectAll();
    names.selectAll();
}

void Scan::deselectAll() {
    accesspoints.deselectAll();
    stations.deselectAll();
    names.deselectAll();
}

void Scan::printAll() {
    accesspoints.printAll();
    stations.printAll();
    names.printAll();
    ssids.printAll();
}

void Scan::printSelected() {
    accesspoints.printSelected();
    stations.printSelected();
    names.printSelected();
}

uint32_t Scan::getPackets(int i) {
    // oldest..newest chronological order; slots not yet filled are 0
    if ((i < 0) || (i >= SCAN_PACKET_LIST_SIZE)) return 0;

    int8_t translatedNum = SCAN_PACKET_LIST_SIZE - packetHistoryCount;

    if (i < translatedNum) return 0;

    // head points at the oldest entry once the ring is full, otherwise at the first free slot;
    // (head + i) mod size maps chronological index i to the ring slot
    return packetHistory[(packetHistoryHead + i) % SCAN_PACKET_LIST_SIZE];
}

String Scan::getMode() {
    switch (scanMode) {
        case SCAN_MODE_OFF:
            return str(SC_MODE_OFF);

        case SCAN_MODE_APS:
            return str(SC_MODE_AP);

        case SCAN_MODE_STATIONS:
            return str(SC_MODE_ST);

        case SCAN_MODE_ALL:
            return str(SC_MODE_ALL);

        case SCAN_MODE_SNIFFER:
            return str(SC_MODE_SNIFFER);

        default:
            return String();
    }
}

double Scan::getScaleFactor(uint8_t height) {
    uint32_t max = getMaxPacket();

    return max ? (double)height / (double)max : 0.0;
}

uint32_t Scan::getMaxPacket() {
    uint32_t max = 0;

    for (int i = 0; i < packetHistoryCount; i++) {
        if (packetHistory[i] > max) max = packetHistory[i];
    }
    return max;
}

uint32_t Scan::getPacketRate() {
    if (packetHistoryCount == 0) return 0;

    return packetHistory[(packetHistoryHead + SCAN_PACKET_LIST_SIZE - 1) % SCAN_PACKET_LIST_SIZE];
}