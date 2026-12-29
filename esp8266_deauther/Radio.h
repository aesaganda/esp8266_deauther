/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

// Single owner for radio mode transitions (AP/web vs. promiscuous monitor).
// The ESP8266 has one radio: sniffing stops the AP/web server, and leaving the
// monitor restores the AP. Centralizing these transitions prevents modules from
// fighting over promiscuous mode / AP state.

#pragma once

#include "Arduino.h"
extern "C" {
  #include "user_interface.h"
}
#include "wifi.h"
#include "settings.h"

enum RadioMode : uint8_t {
    RADIO_OFF = 0,
    RADIO_AP_WEB,
    RADIO_MONITOR
};

namespace radio {
    inline RadioMode& state() {
        static RadioMode m = RADIO_OFF;
        return m;
    }

    inline RadioMode getMode() {
        return state();
    }

    inline bool isMonitoring() {
        return state() == RADIO_MONITOR;
    }

    // Enter promiscuous monitor mode (stops the web AP if it was running).
    inline void enterMonitor() {
        if (state() == RADIO_MONITOR) return;

        wifi::stopAP();
        wifi_promiscuous_enable(true);
        state() = RADIO_MONITOR;
    }

    // Leave monitor mode and restore the AP/web interface when enabled.
    inline void leaveMonitor() {
        wifi_promiscuous_enable(false);

        if (settings::getWebSettings().enabled) {
            wifi::resumeAP();
            state() = RADIO_AP_WEB;
        } else {
            state() = RADIO_OFF;
        }
    }

    // Update state when the AP was started/stopped by other code paths.
    inline void markAP(bool active) {
        if (state() == RADIO_MONITOR) return;
        state() = active ? RADIO_AP_WEB : RADIO_OFF;
    }
}
