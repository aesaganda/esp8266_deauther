/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

#include "IDS.h"
#include "language.h"
#include <LittleFS.h>
#include "Attack.h"

extern String escape(String str);
extern Attack attack;

// ===== IDS ===== //
// idsIsDeauthFlood() / idsIsBeaconFlood() / idsIsProbeFlood() / idsLooksLikeEvilTwin()
// live in IDSLogic.h, see test/test_ids_logic.cpp

void IDS::setEnabled(bool e) {
    enabled = e;

    // don't resurrect an old alert when re-enabled shortly after disabling
    if (!enabled) {
        hasRaised         = false;
        alertAcknowledged = false;
        lastAlertTime     = 0;
        lastAlertLogTime  = 0;
        deauthActive      = false;
        beaconActive      = false;
        probeActive       = false;
        lastAlertKind     = IDS_ALERT_NONE;
    }
}

bool IDS::isEnabled() {
    return enabled;
}

void IDS::setThresholds(uint16_t deauth, uint16_t beacon, uint16_t probe) {
    deauthThreshold = deauth;
    beaconThreshold = beacon;
    probeThreshold  = probe;
}

uint16_t IDS::getDeauthThreshold() {
    return deauthThreshold;
}

uint16_t IDS::getBeaconThreshold() {
    return beaconThreshold;
}

uint16_t IDS::getProbeThreshold() {
    return probeThreshold;
}

bool IDS::isAlerting() {
    return enabled && hasRaised && !alertAcknowledged && (currentTime - lastAlertTime < IDS_ALERT_HOLD_TIME);
}

void IDS::acknowledge() {
    // Keep the alert latched for de-duplication so acknowledging a persistent
    // flood silences the LED/UI instead of re-alerting on the next second.
    alertAcknowledged = true;
}

String IDS::getLastAlert() {
    return lastAlertMsg;
}

uint16_t IDS::getDeauthRate() {
    return deauthRate;
}

uint16_t IDS::getBeaconRate() {
    return beaconRate;
}

uint16_t IDS::getProbeRate() {
    return probeRate;
}

uint16_t IDS::getAlertCount() {
    return alertCount;
}

void IDS::raise(uint8_t kind, const String& msg) {
    if (!enabled) return;

    // Edge-triggered: a flood that persists is only re-raised after
    // IDS_ALERT_REPEAT. Compare the alert kind rather than the full message,
    // because flood messages include the fluctuating frame rate.
    // Distinct evil-twin findings still compare their full messages.
    if (idsShouldSuppressAlert(hasRaised, lastAlertKind, kind, lastAlertMsg.c_str(), msg.c_str(),
                               currentTime - lastAlertChangeTime, IDS_ALERT_REPEAT)) {
        // Keep the displayed detail (latest frame rate / latest alert) fresh
        // without counting, logging or re-arming an acknowledged alert.
        lastAlertMsg = msg;
        return;
    }

    hasRaised           = true;
    alertAcknowledged   = false;
    lastAlertKind       = kind;
    lastAlertMsg        = msg;
    lastAlertTime       = currentTime;
    lastAlertChangeTime = currentTime;

    if (alertCount < 0xFFFF) alertCount++;
    if ((kind < IDS_ALERT_KIND_COUNT) && (kindAlertCounts[kind] < 0xFFFF)) kindAlertCounts[kind]++;

    // throttle logging/serial output so a running attack doesn't spam them
    if ((lastAlertLogTime != 0) && (currentTime - lastAlertLogTime < IDS_ALERT_COOLDOWN)) return;
    lastAlertLogTime = currentTime;

    String line = String('[') + String(currentTime) + String("ms] ") + msg;
    prntln(line);

    // rotate the log file once it exceeds IDS_LOG_MAX_SIZE, keeping the latest entries only
    File logFile = LittleFS.open(IDS_LOG_PATH, "r");

    if (logFile) {
        size_t logSize = logFile.size();
        logFile.close();

        if (logSize >= IDS_LOG_MAX_SIZE) {
            // keep one previous log instead of deleting all history
            String oldPath = String(IDS_LOG_PATH) + String(".old");
            LittleFS.remove(oldPath);
            LittleFS.rename(IDS_LOG_PATH, oldPath);
        }
    }

    String logLine = line + String('\n');
    appendFile(String(IDS_LOG_PATH), logLine);
}

void IDS::onFrameCounts(uint16_t deauths, uint16_t beacons, uint16_t probes) {
    lastFrameCountsTime = currentTime;
    deauthRate          = deauths;
    beaconRate          = beacons;
    probeRate           = probes;

    totalDeauths += deauths;
    totalBeacons += beacons;
    totalProbes  += probes;

    if (!enabled) return;

    // hysteresis: enter at threshold, only clear after the rate drops to half the threshold
    bool deauthNow = !attack.isRunning() &&
                     idsFloodHysteresis(deauthActive, deauths, deauthThreshold, deauthThreshold / 2);
    bool beaconNow = idsFloodHysteresis(beaconActive, beacons, beaconThreshold, beaconThreshold / 2);
    bool probeNow  = idsFloodHysteresis(probeActive, probes, probeThreshold, probeThreshold / 2);

    deauthActive = deauthNow;
    beaconActive = beaconNow;
    probeActive  = probeNow;

    // One alert per window with priority: deauth > beacon > probe.
    // (Previously deauth/beacon/probe raised back-to-back and beacon/probe overwrote lastAlertMsg immediately.)
    uint8_t kind = IDS_ALERT_NONE;

    if (deauthNow) {
        kind       = idsHigherPriority(kind, IDS_ALERT_DEAUTH);
        deauthMsg  = String("Deauth flood detected! ") + String(deauths) + String(" frames/s");
    }
    if (beaconNow) {
        kind       = idsHigherPriority(kind, IDS_ALERT_BEACON);
        beaconMsg  = String("Beacon flood detected! ") + String(beacons) + String(" frames/s");
    }
    if (probeNow) {
        kind       = idsHigherPriority(kind, IDS_ALERT_PROBE);
        probeMsg   = String("Probe flood detected! ") + String(probes) + String(" frames/s");
    }

    if (kind == IDS_ALERT_NONE) {
        // Re-arm instantly when a flood episode has fully cleared. Otherwise a
        // new deauth burst shortly after the previous one would be swallowed by
        // the 30s repeat window. Evil-twin latency is left untouched here.
        if ((lastAlertKind != IDS_ALERT_NONE) && (lastAlertKind != IDS_ALERT_EVILTWIN) &&
            !deauthActive && !beaconActive && !probeActive) {
            hasRaised         = false;
            alertAcknowledged = false;
            lastAlertKind     = IDS_ALERT_NONE;
        }
    } else if (kind == IDS_ALERT_DEAUTH) {
        raise(kind, deauthMsg);
    } else if (kind == IDS_ALERT_BEACON) {
        raise(kind, beaconMsg);
    } else {
        raise(kind, probeMsg);
    }
}

void IDS::onDeauthCount(uint16_t deauthsThisSecond) {
    lastFrameCountsTime = currentTime;
    deauthRate          = deauthsThisSecond;
    totalDeauths       += deauthsThisSecond;

    if (!enabled) return;

    if (!attack.isRunning() && idsIsDeauthFlood(deauthsThisSecond, deauthThreshold)) {
        raise(IDS_ALERT_DEAUTH, String("Deauth flood detected! ") + String(deauthsThisSecond) + String(" frames/s"));
    }
}

void IDS::onBeaconCount(uint16_t beaconsThisSecond) {
    lastFrameCountsTime = currentTime;
    beaconRate          = beaconsThisSecond;
    totalBeacons       += beaconsThisSecond;

    if (!enabled) return;

    if (idsIsBeaconFlood(beaconsThisSecond, beaconThreshold)) {
        raise(IDS_ALERT_BEACON, String("Beacon flood detected! ") + String(beaconsThisSecond) + String(" frames/s"));
    }
}

void IDS::onProbeCount(uint16_t probesThisSecond) {
    lastFrameCountsTime = currentTime;
    probeRate           = probesThisSecond;
    totalProbes        += probesThisSecond;

    if (!enabled) return;

    if (idsIsProbeFlood(probesThisSecond, probeThreshold)) {
        raise(IDS_ALERT_PROBE, String("Probe flood detected! ") + String(probesThisSecond) + String(" frames/s"));
    }
}

void IDS::observeBeacon(const IdsBeaconInfo& beacon) {
    if (idsIsHiddenSsid(beacon.ssid, beacon.ssidLen)) return; // hidden SSIDs carry no twin signal

    const String hidden = str(AP_HIDDE_SSID);
    if (hidden == String(beacon.ssid)) return;

    int sameBssidIndex = -1;
    int freeIndex      = -1;
    int oldestIndex    = 0;
    uint32_t oldestAge = 0xFFFFFFFF;

    for (int i = 0; i < IDS_OBSERVED_APS; i++) {
        if (!observedAPs[i].used) {
            if (freeIndex < 0) freeIndex = i;
            continue;
        }

        if (memcmp(observedAPs[i].info.bssid, beacon.bssid, 6) == 0) {
            sameBssidIndex = i;
            break;
        }

        uint32_t age = currentTime - observedAPs[i].lastSeen;
        if (age > oldestAge) {
            oldestAge   = age;
            oldestIndex = i;
        }
    }

    // compare against every other observed AP with the same SSID (mesh/repeater also matches,
    // but edge-triggered alerts keep this to one notification per distinct message)
    for (int i = 0; i < IDS_OBSERVED_APS; i++) {
        if ((i == sameBssidIndex) || !observedAPs[i].used) continue;

        if (idsLooksLikeEvilTwin(observedAPs[i].info.ssid, observedAPs[i].info.bssid,
                                 beacon.ssid, beacon.bssid)) {
            char clean[33];
            idsSanitize(beacon.ssid, clean, sizeof(clean));

            String note = (observedAPs[i].info.encrypted != beacon.encrypted)
                              ? String(" (encryption mismatch)")
                              : String();

            // Normalize MAC order so A-then-B and B-then-A produce the same
            // alert text; otherwise interleaved beacons defeat de-duplication.
            const uint8_t* firstMac  = observedAPs[i].info.bssid;
            const uint8_t* secondMac = beacon.bssid;
            uint8_t        firstCh   = observedAPs[i].info.channel;
            uint8_t        secondCh  = beacon.channel;

            if (memcmp(firstMac, secondMac, 6) > 0) {
                const uint8_t* tmpMac = firstMac;
                firstMac              = secondMac;
                secondMac             = tmpMac;
                uint8_t tmpCh         = firstCh;
                firstCh               = secondCh;
                secondCh              = tmpCh;
            }

            raise(IDS_ALERT_EVILTWIN,
                  String("Possible evil twin / rogue AP: SSID \"") + String(clean) + String("\" seen on ") +
                  macToStr(firstMac) + String(" (ch ") + String(firstCh) + String(") and ") +
                  macToStr(secondMac) + String(" (ch ") + String(secondCh) + String(")") + note);
        }
    }

    if (sameBssidIndex >= 0) {
        observedAPs[sameBssidIndex].info     = beacon;
        observedAPs[sameBssidIndex].lastSeen = currentTime;
    } else {
        int slot = (freeIndex >= 0) ? freeIndex : oldestIndex;
        observedAPs[slot].used     = true;
        observedAPs[slot].info     = beacon;
        observedAPs[slot].lastSeen = currentTime;
    }
}

void IDS::onBeacon(const IdsBeaconInfo& beacon) {
    if (!enabled) return;

    observeBeacon(beacon);
}

void IDS::checkEvilTwins() {
    // O(n^2) scan over the AP list, fine for the handful of APs an ESP8266 can track.
    int count = accesspoints.count();

    if (count < 2) return;

    const String hidden = str(AP_HIDDE_SSID);

    for (int i = 0; i < count; i++) {
        String ssidA = accesspoints.getSSID(i);

        // empty or hidden placeholder SSIDs are not a meaningful evil-twin signal
        if ((ssidA.length() == 0) || (ssidA == hidden)) continue;

        const uint8_t* macA = accesspoints.getMac(i);

        if (macA == NULL) continue;

        for (int j = i + 1; j < count; j++) {
            String ssidB = accesspoints.getSSID(j);

            if ((ssidB.length() == 0) || (ssidB == hidden)) continue;

            const uint8_t* macB = accesspoints.getMac(j);

            if (macB == NULL) continue;

            if (idsLooksLikeEvilTwin(ssidA.c_str(), macA, ssidB.c_str(), macB)) {
                char cleanSsid[33];
                idsSanitize(ssidA.c_str(), cleanSsid, sizeof(cleanSsid));

                const uint8_t* firstMac  = macA;
                const uint8_t* secondMac = macB;
                uint8_t        firstCh   = accesspoints.getCh(i);
                uint8_t        secondCh  = accesspoints.getCh(j);
                bool           encDiff   = accesspoints.getEnc(i) != accesspoints.getEnc(j);

                if (memcmp(firstMac, secondMac, 6) > 0) {
                    const uint8_t* tmpMac = firstMac;
                    firstMac              = secondMac;
                    secondMac             = tmpMac;
                    uint8_t tmpCh         = firstCh;
                    firstCh               = secondCh;
                    secondCh              = tmpCh;
                }

                String note = encDiff ? String(" (encryption mismatch)") : String();

                raise(IDS_ALERT_EVILTWIN,
                      String("Possible evil twin / rogue AP: SSID \"") + String(cleanSsid) + String("\" seen on ") +
                      macToStr(firstMac) + String(" (ch ") + String(firstCh) + String(") and ") +
                      macToStr(secondMac) + String(" (ch ") + String(secondCh) + String(")") + note);
            }
        }
    }
}

void IDS::update() {
    // rates are per-second frame counts; clear them once sniffing stops delivering updates
    if (((deauthRate != 0) || (beaconRate != 0) || (probeRate != 0)) &&
        (currentTime - lastFrameCountsTime > 2000)) {
        deauthRate = 0;
        beaconRate = 0;
        probeRate  = 0;
    }

    if (!enabled) return;

    if (currentTime - lastEvilTwinScan >= IDS_EVILTWIN_CHECK_INTERVAL) {
        lastEvilTwinScan = currentTime;
        checkEvilTwins();
    }
}

void IDS::clearLog() {
    LittleFS.remove(IDS_LOG_PATH);
    LittleFS.remove(String(IDS_LOG_PATH) + String(".old"));

    // clearing the log also acknowledges/reset the alert state
    alertCount          = 0;
    hasRaised           = false;
    lastAlertTime       = 0;
    lastAlertLogTime    = 0;
    lastAlertChangeTime = 0;
    lastAlertMsg        = String();
    deauthActive        = false;
    beaconActive        = false;
    probeActive         = false;
    lastAlertKind       = IDS_ALERT_NONE;
    alertAcknowledged   = false;

    for (uint8_t i = 0; i < IDS_ALERT_KIND_COUNT; i++) kindAlertCounts[i] = 0;

    // forget passively observed APs so a new detection starts from a clean baseline
    for (int i = 0; i < IDS_OBSERVED_APS; i++) observedAPs[i].used = false;
}

String IDS::getStatusJSON() {
    String json = String('{');
    json.reserve(640);

    json += String("\"enabled\":") + b2s(enabled) + String(',');
    json += String("\"alerting\":") + b2s(isAlerting()) + String(',');
    json += String("\"alerts\":") + String(alertCount) + String(',');
    json += String("\"deauthRate\":") + String(deauthRate) + String(',');
    json += String("\"beaconRate\":") + String(beaconRate) + String(',');
    json += String("\"probeRate\":") + String(probeRate) + String(',');
    json += String("\"totalDeauths\":") + String(totalDeauths) + String(',');
    json += String("\"totalBeacons\":") + String(totalBeacons) + String(',');
    json += String("\"totalProbes\":") + String(totalProbes) + String(',');
    json += String("\"deauthThreshold\":") + String(deauthThreshold) + String(',');
    json += String("\"beaconThreshold\":") + String(beaconThreshold) + String(',');
    json += String("\"probeThreshold\":") + String(probeThreshold) + String(',');
    json += String("\"alertKind\":\"") + String(idsAlertKindName(lastAlertKind)) + String("\",");
    json += String("\"lastAlertTime\":") + String(lastAlertTime) + String(',');
    json += String("\"deauthAlerts\":") + String(kindAlertCounts[IDS_ALERT_DEAUTH]) + String(',');
    json += String("\"beaconAlerts\":") + String(kindAlertCounts[IDS_ALERT_BEACON]) + String(',');
    json += String("\"probeAlerts\":") + String(kindAlertCounts[IDS_ALERT_PROBE]) + String(',');
    json += String("\"evilTwinAlerts\":") + String(kindAlertCounts[IDS_ALERT_EVILTWIN]) + String(',');

    char cleanMsg[160];
    idsSanitize(lastAlertMsg.c_str(), cleanMsg, sizeof(cleanMsg));
    json += String("\"lastAlert\":\"") + escape(String(cleanMsg)) + String("\"");
    json += String('}');

    return json;
}

void IDS::printStatus() {
    prnt(String("IDS: "));
    prntln(enabled ? str(CLI_ON) : str(CLI_OFF));

    prntln(String("Deauth/s: ") + String(deauthRate) + String(" | Beacon/s: ") + String(beaconRate) +
           String(" | Probe/s: ") + String(probeRate));
    prntln(String("Alerts: ") + String(alertCount));
    prntln(String("Thresholds: deauth ") + String(deauthThreshold) + String(" | beacon ") +
           String(beaconThreshold) + String(" | probe ") + String(probeThreshold));

    if (lastAlertMsg.length() > 0) {
        prnt(String("Last alert: "));
        prntln(lastAlertMsg);
    }
}
