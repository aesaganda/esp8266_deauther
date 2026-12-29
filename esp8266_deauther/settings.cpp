/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

#include "settings.h"

#include "A_config.h"     // Default Settings
#include <stddef.h>       // offsetof
#include "Checksum.h"     // crc32()
#include "language.h"     // prnt and prntln
#include "EEPROMHelper.h" // To load and save settings_t
#include "debug.h"
#include "LanguageCodes.h"

#define MAGIC_NUM 3416245

// CRC32 over the settings payload (everything before the crc field).
// Detects partial/corrupt EEPROM writes instead of silently loading garbage.
static uint32_t settingsComputeCRC(const settings_t& s) {
    return crc32((const uint8_t*)&s, offsetof(settings_t, crc));
}

extern bool writeFile(String path, String& buf);
extern void getRandomMac(uint8_t* mac);
extern bool macValid(uint8_t* mac);

// escape a string so it is always valid JSON and safe for the web settings page
String jsonEscape(const String& value) {
    String out;
    out.reserve(value.length() + 8);

    for (uint32_t i = 0; i < value.length(); i++) {
        char c = value.charAt(i);

        if ((c == '\\') || (c == '"')) {
            out += '\\';
            out += c;
        } else if ((c >= 0x20) && (c <= 0x7E)) {
            out += c;
        } else {
            out += '?';
        }
    }

    return out;
}

#define JSON_FLAG(_NAME, _VALUE)\
    str += String('"') + String(FPSTR(_NAME)) + String(F("\":")) + String(_VALUE ? "true" : "false") + String(',');

#define JSON_VALUE(_NAME, _VALUE)\
    str += String('"') + String(FPSTR(_NAME)) + String(F("\":\"")) + jsonEscape(String(_VALUE)) + String(F("\","));

#define JSON_INT(_NAME, _VALUE)\
    str += String('"') + String(FPSTR(_NAME)) + String(F("\":")) + String(_VALUE) + String(',');

#define JSON_HEX(_NAME, _BYTES, _LEN)\
    str += String('"') + String(FPSTR(_NAME)) + String(F("\":\""));\
    for (int i = 0; i<_LEN; i++) {\
        if (i > 0) str            += ':';\
        if (_BYTES[i] < 0x10) str += '0';\
        str                       += String(_BYTES[i], HEX);\
    }\
    str += String(F("\","));

#define JSON_DEC(_NAME, _BYTES, _LEN)\
    str += String(F("\"")) + String(FPSTR(_NAME)) + String(F("\":\""));\
    for (int i = 0; i<_LEN; i++) {\
        if (i > 0) str += '.';\
        str            += String(_BYTES[i]);\
    }\
    str += String(F("\","));


namespace settings {
    // ========== PRIVATE ========== //
    const char* SETTINGS_PATH = "/settings.json";

    settings_t data;
    bool changed = false;

    void get_json(String& str) {
        str = String();
        str.reserve(600);

        str += '{';

        // Version
        JSON_VALUE(S_JSON_VERSION, DEAUTHER_VERSION);

        // Autosave
        JSON_FLAG(S_JSON_AUTOSAVE, data.autosave.enabled);
        JSON_INT(S_JSON_AUTOSAVETIME, data.autosave.time);

        // Attack
        JSON_FLAG(S_JSON_BEACONCHANNEL, data.attack.attack_all_ch);
        JSON_FLAG(S_JSON_RANDOMTX, data.attack.random_tx);
        JSON_INT(S_JSON_ATTACKTIMEOUT, data.attack.timeout);
        JSON_INT(S_JSON_DEAUTHSPERTARGET, data.attack.deauths_per_target);
        JSON_INT(S_JSON_DEAUTHREASON, data.attack.deauth_reason);
        JSON_FLAG(S_JSON_BEACONINTERVAL, data.attack.beacon_interval == INTERVAL_1S);
        JSON_INT(S_JSON_PROBESPERSSID, data.attack.probe_frames_per_ssid);

        // WiFi
        JSON_INT(S_JSON_CHANNEL, data.wifi.channel);
        JSON_HEX(S_JSON_MACST, data.wifi.mac_st, 6);
        JSON_HEX(S_JSON_MACAP, data.wifi.mac_ap, 6);

        // Sniffer
        JSON_INT(S_JSON_CHTIME, data.sniffer.channel_time);
        JSON_INT(S_JSON_MIN_DEAUTHS, data.sniffer.min_deauth_frames);

        // Access Point
        JSON_VALUE(S_JSON_SSID, data.ap.ssid);
        // Never expose the AP password over /settings.json. The web UI shows a
        // blank password field and only sends a new value when one is typed in.
        JSON_VALUE(S_JSON_PASSWORD, "");
        JSON_FLAG(S_JSON_HIDDEN, data.ap.hidden);
        JSON_DEC(S_JSON_IP, data.ap.ip, 4);

        // Web Interface
        JSON_FLAG(S_JSON_WEBINTERFACE, data.web.enabled);
        JSON_FLAG(S_JSON_CAPTIVEPORTAL, data.web.captive_portal);
        JSON_FLAG(S_JSON_WEB_SPIFFS, data.web.use_spiffs);
        JSON_VALUE(S_JSON_LANG, data.web.lang);

        // CLI
        JSON_FLAG(S_JSON_SERIALINTERFACE, data.cli.enabled);
        JSON_FLAG(S_JSON_SERIAL_ECHO, data.cli.serial_echo);

        // LED
        JSON_FLAG(S_JSON_LEDENABLED, data.led.enabled);

        // Display
        JSON_FLAG(S_JSON_DISPLAYINTERFACE, data.display.enabled);
        JSON_INT(S_JSON_DISPLAY_TIMEOUT, data.display.timeout);

        // IDS
        JSON_FLAG(S_JSON_IDSENABLED, data.ids.enabled);
        JSON_INT(S_JSON_IDS_DEAUTH_THRESHOLD, data.ids.deauth_threshold);
        JSON_INT(S_JSON_IDS_BEACON_THRESHOLD, data.ids.beacon_threshold);
        JSON_INT(S_JSON_IDS_PROBE_THRESHOLD, data.ids.probe_threshold);

        str.setCharAt(str.length()-1, '}');
    }

    // ========== PUBLIC ========== //
    void load() {
        debugF("Loading settings...");

        // read data from eeproms
        settings_t newData;

        EEPROMHelper::getObject(SETTINGS_ADDR, newData);

        bool migrated = false;

        // check magic number and CRC integrity
        bool validMagic = (newData.magic_num == MAGIC_NUM);
        bool validCRC   = false;

        if (validMagic) {
            if (newData.crc == settingsComputeCRC(newData)) {
                validCRC = true;
            } else if ((newData.crc == 0) || (newData.crc == 0xFFFFFFFFUL)) {
                // settings written by older firmware have no CRC field yet (zeroed or erased EEPROM):
                // accept once, run the migrations below and write the new format with a CRC
                validCRC = true;
                migrated = true;
            }
        }

        if (validMagic && validCRC) {
            data                  = newData;
            data.version.major    = DEAUTHER_VERSION_MAJOR;
            data.version.minor    = DEAUTHER_VERSION_MINOR;
            data.version.revision = DEAUTHER_VERSION_REVISION;

            // deterministic migration between IDS settings schema versions
            if ((data.ids.magic != IDS_SETTINGS_MAGIC) && (data.ids.magic != IDS_SETTINGS_MAGIC_V1)) {
                // older firmware did not write the IDS field at all
                data.ids.enabled          = IDS_ENABLED;
                data.ids.deauth_threshold = IDS_DEAUTH_FLOOD_THRESHOLD;
                data.ids.beacon_threshold = IDS_BEACON_FLOOD_THRESHOLD;
                data.ids.probe_threshold  = IDS_PROBE_FLOOD_THRESHOLD;
                data.ids.magic            = IDS_SETTINGS_MAGIC;
                migrated                  = true;
            } else if (data.ids.magic == IDS_SETTINGS_MAGIC_V1) {
                // v1 only had "enabled"; keep it and add default thresholds
                data.ids.deauth_threshold = IDS_DEAUTH_FLOOD_THRESHOLD;
                data.ids.beacon_threshold = IDS_BEACON_FLOOD_THRESHOLD;
                data.ids.probe_threshold  = IDS_PROBE_FLOOD_THRESHOLD;
                data.ids.magic            = IDS_SETTINGS_MAGIC;
                migrated                  = true;
            }

            debuglnF("OK");
        } else {
            if (validMagic) debuglnF("CRC mismatch - resetting");
            debuglnF("Invalid Hash");

            /*debug(data.magic_num);
               debugF(" != ");
               debugln(MAGIC_NUM);*/

            reset();
            migrated = true;
        }

        // check and fix mac
        if (!macValid(data.wifi.mac_st)) {
            getRandomMac(data.wifi.mac_st);
            migrated = true;
        }
        if (!macValid(data.wifi.mac_ap)) {
            getRandomMac(data.wifi.mac_ap);
            migrated = true;
        }

        // sanitize out-of-range values persisted by older/edited firmware
        if ((data.wifi.channel < 1) || (data.wifi.channel > 14)) {
            data.wifi.channel = 1;
            migrated          = true;
        }
        if (data.autosave.time < 1000) {
            data.autosave.time = AUTOSAVE_TIME;
            migrated           = true;
        }
        if (data.display.timeout > 604800UL) {
            data.display.timeout = DISPLAY_TIMEOUT;
            migrated             = true;
        }
        if (data.sniffer.channel_time < 10) {
            data.sniffer.channel_time = CH_TIME;
            migrated                  = true;
        }
        if ((data.attack.deauths_per_target < 1) || (data.attack.probe_frames_per_ssid < 1)) {
            data.attack.deauths_per_target    = DEAUTHS_PER_TARGET;
            data.attack.probe_frames_per_ssid = PROBE_FRAMES_PER_SSID;
            migrated                          = true;
        }
        if (!languageCodeSupported(data.web.lang)) {
            memset(data.web.lang, 0, sizeof(data.web.lang));
            strncpy(data.web.lang, DEFAULT_LANG, sizeof(data.web.lang) - 1);
            migrated = true;
        }

        data.crc = settingsComputeCRC(data);

        if (migrated) save(true);
        else changed = false;
    }

    void reset() {
        data.magic_num = MAGIC_NUM;

        data.version.major    = DEAUTHER_VERSION_MAJOR;
        data.version.minor    = DEAUTHER_VERSION_MINOR;
        data.version.revision = DEAUTHER_VERSION_REVISION;

        data.attack.attack_all_ch         = ATTACK_ALL_CH;
        data.attack.random_tx             = RANDOM_TX;
        data.attack.timeout               = ATTACK_TIMEOUT;
        data.attack.deauths_per_target    = DEAUTHS_PER_TARGET;
        data.attack.deauth_reason         = DEAUTH_REASON;
        data.attack.beacon_interval       = BEACON_INTERVAL_100MS ? beacon_interval_t::INTERVAL_100MS : beacon_interval_t::INTERVAL_1S;
        data.attack.probe_frames_per_ssid = PROBE_FRAMES_PER_SSID;

        data.wifi.channel = 1;
        getRandomMac(data.wifi.mac_st);
        getRandomMac(data.wifi.mac_ap);

        data.sniffer.channel_time      = CH_TIME;
        data.sniffer.min_deauth_frames = MIN_DEAUTH_FRAMES;

        strncpy(data.ap.ssid, AP_SSID, 32);
        data.ap.ssid[32] = '\0';
        strncpy(data.ap.password, AP_PASSWD, 64);
        data.ap.password[64] = '\0';
        data.ap.hidden = AP_HIDDEN;
        uint8_t ip[4] = AP_IP_ADDR;

        memcpy(data.ap.ip, ip, 4);

        data.web.enabled        = WEB_ENABLED;
        data.web.captive_portal = WEB_CAPTIVE_PORTAL;
        data.web.use_spiffs     = WEB_USE_SPIFFS;
        memcpy(data.web.lang, DEFAULT_LANG, 3);

        data.cli.enabled     = CLI_ENABLED;
        data.cli.serial_echo = CLI_ECHO;

        data.led.enabled = USE_LED;

        data.display.enabled = USE_DISPLAY;
        data.display.timeout = DISPLAY_TIMEOUT;

        data.ids.enabled          = IDS_ENABLED;
        data.ids.magic            = IDS_SETTINGS_MAGIC;
        data.ids.deauth_threshold = IDS_DEAUTH_FLOOD_THRESHOLD;
        data.ids.beacon_threshold = IDS_BEACON_FLOOD_THRESHOLD;
        data.ids.probe_threshold  = IDS_PROBE_FLOOD_THRESHOLD;

        data.autosave.enabled = AUTOSAVE_ENABLED;
        data.autosave.time    = AUTOSAVE_TIME;

        changed = true;

        debuglnF("Settings reset to default");
    }

    void save(bool force) {
        if (force || changed) {
            data.crc = settingsComputeCRC(data);
            EEPROMHelper::saveObject(SETTINGS_ADDR, data);

            changed = false;

            String json_buffer;
            get_json(json_buffer);

            if (writeFile(SETTINGS_PATH, json_buffer)) {
                debugF("Settings saved in ");
            } else {
                debugF("ERROR: saving ");
            }

            debugln(SETTINGS_PATH);
        }
    }

    void print() {
        String json_buffer;

        get_json(json_buffer);

        json_buffer.replace("\":", ": ");
        json_buffer.replace(": 0\r\n", ": false\r\n");
        json_buffer.replace(": 1\r\n", ": true\r\n");
        json_buffer.replace("\"", "");
        json_buffer.replace("{", "");
        json_buffer.replace("}", "");
        json_buffer.replace(",", "\r\n");

        debuglnF("[========== Settings ==========]");
        debugln(json_buffer);
    }

    // ===== GETTERS ===== //

    const settings_t& getAllSettings() {
        return data;
    }

    const version_t& getVersion() {
        return data.version;
    }

    const autosave_settings_t& getAutosaveSettings() {
        return data.autosave;
    }

    const attack_settings_t& getAttackSettings() {
        return data.attack;
    }

    const wifi_settings_t& getWifiSettings() {
        return data.wifi;
    }

    const sniffer_settings_t& getSnifferSettings() {
        return data.sniffer;
    }

    const access_point_settings_t& getAccessPointSettings() {
        return data.ap;
    }

    const web_settings_t& getWebSettings() {
        return data.web;
    }

    const cli_settings_t& getCLISettings() {
        return data.cli;
    }

    const led_settings_t& getLEDSettings() {
        return data.led;
    }

    const display_settings_t& getDisplaySettings() {
        return data.display;
    }

    const ids_settings_t& getIDSettings() {
        return data.ids;
    }

    // ===== SETTERS ===== //

    void setAllSettings(settings_t& newSettings) {
        newSettings.version = data.version;
        data                = newSettings;
        changed             = true;
    }

    void setAutosaveSettings(const autosave_settings_t& autosave) {
        data.autosave = autosave;
        changed       = true;
    }

    void setAttackSettings(const attack_settings_t& attack) {
        data.attack = attack;
        changed     = true;
    }

    void setWifiSettings(const wifi_settings_t& wifi) {
        data.wifi = wifi;
        changed   = true;
    }

    void setSnifferSettings(const sniffer_settings_t& sniffer) {
        data.sniffer = sniffer;
        changed      = true;
    }

    void setAccessPointSettings(const access_point_settings_t& ap) {
        data.ap = ap;
        changed = true;
    }

    void setWebSettings(const web_settings_t& web) {
        data.web = web;
        changed  = true;
    }

    void setCLISettings(const cli_settings_t& cli) {
        data.cli = cli;
        changed  = true;
    }

    void setLEDSettings(const led_settings_t& led) {
        data.led = led;
        changed  = true;
    }

    void setDisplaySettings(const display_settings_t& display) {
        data.display = display;
        changed      = true;
    }

    void setIDSettings(const ids_settings_t& ids) {
        data.ids = ids;
        changed  = true;
    }
}