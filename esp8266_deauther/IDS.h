/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

#pragma once

#include "Arduino.h"
#include "Accesspoints.h"
#include "IDSLogic.h"

// Default flood thresholds (configurable at runtime via settings/CLI, see A_config.h)
#ifndef IDS_DEAUTH_FLOOD_THRESHOLD
  #define IDS_DEAUTH_FLOOD_THRESHOLD 10
#endif

#ifndef IDS_BEACON_FLOOD_THRESHOLD
  #define IDS_BEACON_FLOOD_THRESHOLD 100
#endif

#ifndef IDS_PROBE_FLOOD_THRESHOLD
  #define IDS_PROBE_FLOOD_THRESHOLD 50
#endif

// how many passively observed APs the evil-twin table tracks
#define IDS_OBSERVED_APS 24

// how often (ms) the AP list is rescanned for duplicate SSIDs (evil twins)
#define IDS_EVILTWIN_CHECK_INTERVAL 4000

// minimum time (ms) between two log/alert lines, so a running attack doesn't flood the log
#define IDS_ALERT_COOLDOWN 10000

// identical alert repeated while the condition persists is only re-raised after this interval
#define IDS_ALERT_REPEAT 30000

// how long (ms) an alert keeps the ALERT LED/state active after it last fired
#define IDS_ALERT_HOLD_TIME 5000

// cap the log size so a long-running alert can't fill up the filesystem
#define IDS_LOG_MAX_SIZE 4096

#define IDS_LOG_PATH "/ids.log"

extern Accesspoints accesspoints;
extern uint32_t currentTime;
extern bool appendFile(String path, String& buf);
extern String macToStr(const uint8_t* mac);

class IDS {
    public:
        void update();                                  // call every loop() - scans for evil twins
        void onFrameCounts(uint16_t deauths, uint16_t beacons, uint16_t probes); // call once per second
        void onDeauthCount(uint16_t deauthsThisSecond); // backwards compatible helper
        void onBeaconCount(uint16_t beaconsThisSecond);
        void onProbeCount(uint16_t probesThisSecond);

        // passive beacon observation (called from the main loop after sniffing)
        void onBeacon(const IdsBeaconInfo& beacon);

        void setEnabled(bool e);
        bool isEnabled();

        void     setThresholds(uint16_t deauth, uint16_t beacon, uint16_t probe);
        uint16_t getDeauthThreshold();
        uint16_t getBeaconThreshold();
        uint16_t getProbeThreshold();

        bool isAlerting();     // true for a short time after the most recent alert
        void acknowledge();    // clears current alert hold (LED/display/UI)
        String getLastAlert(); // human readable description of the most recent alert
        String getStatusJSON();

        uint16_t getDeauthRate();
        uint16_t getBeaconRate();
        uint16_t getProbeRate();
        uint16_t getAlertCount();

        void clearLog();
        void printStatus();

    private:
        void checkEvilTwins();
        void raise(uint8_t kind, const String& msg);

        bool enabled = true;

        bool hasRaised         = false;
        bool alertAcknowledged = false;

        uint32_t lastEvilTwinScan    = 0;
        uint32_t lastAlertLogTime    = 0;
        uint32_t lastAlertTime       = 0;
        uint32_t lastAlertChangeTime = 0;
        uint32_t lastFrameCountsTime = 0;

        uint16_t deauthThreshold = IDS_DEAUTH_FLOOD_THRESHOLD;
        uint16_t beaconThreshold = IDS_BEACON_FLOOD_THRESHOLD;
        uint16_t probeThreshold  = IDS_PROBE_FLOOD_THRESHOLD;

        uint16_t deauthRate = 0;
        uint16_t beaconRate = 0;
        uint16_t probeRate  = 0;

        bool deauthActive = false;
        bool beaconActive = false;
        bool probeActive  = false;

        uint8_t lastAlertKind = IDS_ALERT_NONE; // kind of the currently latched alert
        String  deauthMsg, beaconMsg, probeMsg;   // pending per-type messages for the current window

        struct ObservedAP {
            IdsBeaconInfo info;
            uint32_t      lastSeen;
            bool          used;
        };
        ObservedAP observedAPs[IDS_OBSERVED_APS];
        void       observeBeacon(const IdsBeaconInfo& beacon);

        uint32_t totalDeauths = 0;
        uint32_t totalBeacons = 0;
        uint32_t totalProbes  = 0;
        uint16_t alertCount   = 0;
        uint16_t kindAlertCounts[IDS_ALERT_KIND_COUNT] = { 0 }; // alerts per kind

        String lastAlertMsg = String();
};
