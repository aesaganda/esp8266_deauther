/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

#include "wifi.h"

extern "C" {
    #include "user_interface.h"
}

#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <ESP8266mDNS.h>
#include <LittleFS.h>

#include "language.h"
#include "debug.h"
#include "settings.h"
#include "CLI.h"
#include "Attack.h"
#include "Scan.h"
#include "Radio.h"
#include "WebSecurity.h"
#include "LanguageCodes.h"

extern bool progmemToSpiffs(const char* adr, int len, String path);
extern String escape(String str);
extern void setWifiChannel(uint8_t ch, bool force);

#include "webfiles.h"

extern Scan   scan;
extern CLI    cli;
extern Attack attack;
extern IDS    ids;

typedef enum wifi_mode_t {
    off = 0,
    ap  = 1,
    st  = 2
} wifi_mode_t;

typedef struct ap_settings_t {
    char    path[33];
    char    ssid[33];
    char    password[65];
    uint8_t channel;
    bool    hidden;
    bool    captive_portal;
} ap_settings_t;

namespace wifi {
    // ===== PRIVATE ===== //
    wifi_mode_t   mode;
    ap_settings_t ap_settings;
    bool          routesRegistered = false;

    // Server and other global objects
    ESP8266WebServer server(80);
    DNSServer dns;
    IPAddress ip WEB_IP_ADDR;
    IPAddress    netmask(255, 255, 255, 0);

    void setPath(String path) {
        if (path.charAt(0) != '/') {
            path = '/' + path;
        }

        // The file handler only serves files below this directory. Never allow
        // the filesystem root ("/") or traversal sequences: that would expose
        // /settings.json, /ids.log and /autostart.txt over HTTP.
        if (path.length() > 32) {
            debuglnF("ERROR: Path longer than 32 characters");
        } else if ((path.length() < 2) || (path == "/") || (path.indexOf("..") >= 0) || (path.indexOf("\\") >= 0)) {
            debuglnF("ERROR: Invalid web path (must be a subdirectory such as /web)");
        } else {
            strncpy(ap_settings.path, path.c_str(), 32);
            ap_settings.path[32] = '\0';
        }
    }

    void setSSID(String ssid) {
        if (ssid.length() > 32) {
            debuglnF("ERROR: SSID longer than 32 characters");
        } else {
            strncpy(ap_settings.ssid, ssid.c_str(), 32);
            ap_settings.ssid[32] = '\0';
        }
    }

    void setPassword(String password) {
        if (password.length() > 64) {
            debuglnF("ERROR: Password longer than 64 characters");
        } else if (password.length() < 8) {
            debuglnF("ERROR: Password must be at least 8 characters long");
        } else {
            strncpy(ap_settings.password, password.c_str(), 64);
            ap_settings.password[64] = '\0';
        }
    }

    void setChannel(uint8_t ch) {
        if ((ch < 1) || (ch > 14)) {
            debuglnF("ERROR: Channel must be withing the range of 1-14");
        } else {
            ap_settings.channel = ch;
        }
    }

    void setHidden(bool hidden) {
        ap_settings.hidden = hidden;
    }

    void setCaptivePortal(bool captivePortal) {
        ap_settings.captive_portal = captivePortal;
    }

    // Security headers applied to every UI/API response. Inline event handlers are
    // still used by the existing UI, so script-src keeps 'unsafe-inline'; framing,
    // base-URI and form targets are locked down instead.
    void addSecurityHeaders() {
        server.sendHeader("X-Content-Type-Options", "nosniff");
        server.sendHeader("X-Frame-Options", "DENY");
        server.sendHeader("Referrer-Policy", "same-origin");
        server.sendHeader("Content-Security-Policy",
                          "default-src 'self'; img-src 'self' data:; style-src 'self' 'unsafe-inline'; "
                          "script-src 'self' 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'");
    }

    void handleFileList() {
        if (!server.hasArg("dir")) {
            server.send(500, str(W_TXT), str(W_BAD_ARGS));
            return;
        }

        String path = server.arg("dir");

        // only allow listing inside the web root; never expose /settings.json or other root files
        if ((path.indexOf("..") >= 0) || ((path != "/web") && (path.indexOf("/web/") != 0))) {
            server.send(403, str(W_TXT), String("Forbidden"));
            return;
        }

        Dir dir = LittleFS.openDir(path);

        String output = String('{'); // {
        File   entry;
        bool   first = true;

        while (dir.next()) {
            entry = dir.openFile("r");

            if (first) first = false;
            else output += ',';                                                // ,
            output += '[';                                                     // [
            output += '"' + escape(String(entry.name())) + '"';                // "filename"
            output += ']';                                                     // ]

            entry.close();
        }

        output += CLOSE_BRACKET;
        addSecurityHeaders();
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, str(W_JSON).c_str(), output);
    }

    String getContentType(String filename) {
        if (server.hasArg("download")) return String(F("application/octet-stream"));

        // serve gzipped assets by their underlying type (e.g. index.html.gz -> text/html)
        if (filename.endsWith(str(W_DOT_GZIP))) filename = filename.substring(0, filename.length() - 3);

        if (filename.endsWith(str(W_DOT_HTM))) return str(W_HTML);
        else if (filename.endsWith(str(W_DOT_HTML))) return str(W_HTML);
        else if (filename.endsWith(str(W_DOT_CSS))) return str(W_CSS);
        else if (filename.endsWith(str(W_DOT_JS))) return str(W_JS);
        else if (filename.endsWith(str(W_DOT_PNG))) return str(W_PNG);
        else if (filename.endsWith(str(W_DOT_GIF))) return str(W_GIF);
        else if (filename.endsWith(str(W_DOT_JPG))) return str(W_JPG);
        else if (filename.endsWith(str(W_DOT_ICON))) return str(W_ICON);
        else if (filename.endsWith(str(W_DOT_XML))) return str(W_XML);
        else if (filename.endsWith(str(W_DOT_PDF))) return str(W_XPDF);
        else if (filename.endsWith(str(W_DOT_ZIP))) return str(W_XZIP);
        else if (filename.endsWith(str(W_DOT_JSON))) return str(W_JSON);
        else if (filename.endsWith(F(".lang"))) return str(W_JSON);
        else if (filename.endsWith(F(".svg"))) return F("image/svg+xml");
        return str(W_TXT);
    }

    bool handleFileRead(String path) {
        // prnt(W_AP_REQUEST);
        // prnt(path);

        if ((path.indexOf("..") >= 0) || (path.indexOf("\\") >= 0)) return false;
        if (path.charAt(0) != '/') path = '/' + path;
        if (path.charAt(path.length() - 1) == '/') path += String(F("index.html"));

        String contentType = getContentType(path);

        if (!LittleFS.exists(path)) {
            if (LittleFS.exists(path + str(W_DOT_GZIP))) path += str(W_DOT_GZIP);
            else if (LittleFS.exists(String(ap_settings.path) + path)) path = String(ap_settings.path) + path;
            else if (LittleFS.exists(String(ap_settings.path) + path + str(W_DOT_GZIP))) path = String(ap_settings.path) + path + str(W_DOT_GZIP);
            else {
                // prntln(W_NOT_FOUND);
                return false;
            }
        }

        // only serve files from the web asset directory; never expose root state files
        // (/settings.json, /ids.log, /autostart.txt, ...) through the generic file handler
        String webPrefix = String(ap_settings.path);
        if (webPrefix.charAt(0) != '/') webPrefix = '/' + webPrefix;
        if (webPrefix.charAt(webPrefix.length() - 1) != '/') webPrefix += '/';
        if (path.indexOf(webPrefix) != 0) return false;

        File file = LittleFS.open(path, "r");

        if (!file) return false;

        bool gzipped = path.endsWith(str(W_DOT_GZIP));

        // only cache immutable static assets; settings/scan JSON and logs must stay fresh
        bool cacheable = path.endsWith(".html") || path.endsWith(".html.gz") ||
                         path.endsWith(".css") || path.endsWith(".css.gz") ||
                         path.endsWith(".js") || path.endsWith(".js.gz") ||
                         path.endsWith(".png") || path.endsWith(".gif") || path.endsWith(".jpg") ||
                         path.endsWith(".ico") || path.endsWith(".svg") || path.endsWith(".lang");

        addSecurityHeaders();
        if (gzipped) server.sendHeader("Content-Encoding", "gzip");
        server.sendHeader("Cache-Control", cacheable ? "max-age=3600" : "no-store");
        server.streamFile(file, contentType);
        file.close();
        // prnt(SPACE);
        // prntln(W_OK);

        return true;
    }

    void sendStateFile(const char* path) {
        File file = LittleFS.open(path, "r");

        addSecurityHeaders();
        server.sendHeader("Cache-Control", "no-store");

        if (!file) {
            server.send(404, str(W_TXT), str(W_FILE_NOT_FOUND));
            return;
        }

        server.streamFile(file, str(W_JSON));
        file.close();
    }

    void sendProgmem(const char* ptr, size_t size, const char* type) {
        addSecurityHeaders();
        server.sendHeader("Content-Encoding", "gzip");
        server.sendHeader("Cache-Control", "max-age=3600");
        server.send_P(200, str(type).c_str(), ptr, size);
    }

    void sendTextFile(const char* path) {
        File file = LittleFS.open(path, "r");

        addSecurityHeaders();
        server.sendHeader("Cache-Control", "no-store");

        if (!file) {
            server.send(404, str(W_TXT), str(W_FILE_NOT_FOUND));
            return;
        }

        server.streamFile(file, str(W_TXT));
        file.close();
    }

    // ===== PUBLIC ====== //
    void begin() {
        // Set settings (fall back to safe defaults if stored values are invalid)
        ap_settings.channel = 1;
        setPath("/web");
        String ssid = String(settings::getAccessPointSettings().ssid);
        if (ssid.length() == 0) ssid = String(AP_SSID);
        setSSID(ssid);
        String password = String(settings::getAccessPointSettings().password);
        if ((password.length() < 8) || (password.length() > 64)) password = String(AP_PASSWD);
        setPassword(password);
        setChannel(settings::getWifiSettings().channel);
        setHidden(settings::getAccessPointSettings().hidden);
        setCaptivePortal(settings::getWebSettings().captive_portal);

        // copy web files to SPIFFS
        if (settings::getWebSettings().use_spiffs) {
            copyWebFiles(false);
        }

        // Set mode
        mode = wifi_mode_t::off;
        WiFi.mode(WIFI_OFF);
        wifi_set_opmode(STATION_MODE);

        // Set mac address
        wifi_set_macaddr(STATION_IF, (uint8_t*)settings::getWifiSettings().mac_st);
        wifi_set_macaddr(SOFTAP_IF, (uint8_t*)settings::getWifiSettings().mac_ap);

        // keep the global radio channel in sync with the configured channel
        setWifiChannel(ap_settings.channel, true);
    }

    String getMode() {
        switch (mode) {
            case wifi_mode_t::off:
                return "OFF";
            case wifi_mode_t::ap:
                return "AP";
            case wifi_mode_t::st:
                return "ST";
            default:
                return String();
        }
    }

    void printStatus() {
        prnt(String(F("[WiFi] Path: '")));
        prnt(ap_settings.path);
        prnt(String(F("', Mode: '")));
        prnt(getMode());
        prnt(String(F("', SSID: '")));
        prnt(ap_settings.ssid);
        prnt(String(F("', password: '")));
        // never print the AP password in plain text on serial/logs
        for (size_t i = 0; i < strlen(ap_settings.password); i++) prnt('*');
        prnt(String(F("', channel: '")));
        prnt(ap_settings.channel);
        prnt(String(F("', hidden: ")));
        prnt(b2s(ap_settings.hidden));
        prnt(String(F(", captive-portal: ")));
        prntln(b2s(ap_settings.captive_portal));
    }

    void startNewAP(String path, String ssid, String password, uint8_t ch, bool hidden, bool captivePortal) {
        setPath(path);
        setSSID(ssid);
        setPassword(password);
        setChannel(ch);
        setHidden(hidden);
        setCaptivePortal(captivePortal);

        startAP();
    }

    /*
        void startAP(String path) {
            setPath(path):

            startAP();
        }
     */
    void startAP() {
        // never register all routes twice (would leak/duplicate handlers); routes are registered once below
        if (routesRegistered) {
            WiFi.softAPConfig(ip, ip, netmask);
            WiFi.softAP(ap_settings.ssid, ap_settings.password, ap_settings.channel, ap_settings.hidden);
            setWifiChannel(ap_settings.channel, true);

            if (mode != wifi_mode_t::ap) {
                mode = wifi_mode_t::ap;
                prntln(W_STARTED_AP);
            }
            return;
        }

        WiFi.softAPConfig(ip, ip, netmask);
        WiFi.softAP(ap_settings.ssid, ap_settings.password, ap_settings.channel, ap_settings.hidden);
        setWifiChannel(ap_settings.channel, true);

        dns.setErrorReplyCode(DNSReplyCode::NoError);
        dns.start(53, "*", ip);

        MDNS.begin(WEB_URL);

        server.on("/list", HTTP_GET, handleFileList); // list directory

        #ifdef USE_PROGMEM_WEB_FILES
        // ================================================================
        // paste here the output of the webConverter.py
        if (!settings::getWebSettings().use_spiffs) {
            server.on("/", HTTP_GET, []() {
                sendProgmem(indexhtml, sizeof(indexhtml), W_HTML);
            });
            server.on("/index.html", HTTP_GET, []() {
                sendProgmem(indexhtml, sizeof(indexhtml), W_HTML);
            });
            server.on("/scan.html", HTTP_GET, []() {
                sendProgmem(scanhtml, sizeof(scanhtml), W_HTML);
            });
            server.on("/info.html", HTTP_GET, []() {
                sendProgmem(infohtml, sizeof(infohtml), W_HTML);
            });
            server.on("/ssids.html", HTTP_GET, []() {
                sendProgmem(ssidshtml, sizeof(ssidshtml), W_HTML);
            });
            server.on("/attack.html", HTTP_GET, []() {
                sendProgmem(attackhtml, sizeof(attackhtml), W_HTML);
            });
            server.on("/settings.html", HTTP_GET, []() {
                sendProgmem(settingshtml, sizeof(settingshtml), W_HTML);
            });
            server.on("/ids.html", HTTP_GET, []() {
                sendProgmem(idshtml, sizeof(idshtml), W_HTML);
            });
            server.on("/style.css", HTTP_GET, []() {
                sendProgmem(stylecss, sizeof(stylecss), W_CSS);
            });
            server.on("/js/ssids.js", HTTP_GET, []() {
                sendProgmem(ssidsjs, sizeof(ssidsjs), W_JS);
            });
            server.on("/js/site.js", HTTP_GET, []() {
                sendProgmem(sitejs, sizeof(sitejs), W_JS);
            });
            server.on("/js/attack.js", HTTP_GET, []() {
                sendProgmem(attackjs, sizeof(attackjs), W_JS);
            });
            server.on("/js/scan.js", HTTP_GET, []() {
                sendProgmem(scanjs, sizeof(scanjs), W_JS);
            });
            server.on("/js/settings.js", HTTP_GET, []() {
                sendProgmem(settingsjs, sizeof(settingsjs), W_JS);
            });
            server.on("/js/ids.js", HTTP_GET, []() {
                sendProgmem(idsjs, sizeof(idsjs), W_JS);
            });
            server.on("/lang/hu.lang", HTTP_GET, []() {
                sendProgmem(hulang, sizeof(hulang), W_JSON);
            });
            server.on("/lang/ja.lang", HTTP_GET, []() {
                sendProgmem(jalang, sizeof(jalang), W_JSON);
            });
            server.on("/lang/nl.lang", HTTP_GET, []() {
                sendProgmem(nllang, sizeof(nllang), W_JSON);
            });
            server.on("/lang/fi.lang", HTTP_GET, []() {
                sendProgmem(filang, sizeof(filang), W_JSON);
            });
            server.on("/lang/cn.lang", HTTP_GET, []() {
                sendProgmem(cnlang, sizeof(cnlang), W_JSON);
            });
            server.on("/lang/ru.lang", HTTP_GET, []() {
                sendProgmem(rulang, sizeof(rulang), W_JSON);
            });
            server.on("/lang/pl.lang", HTTP_GET, []() {
                sendProgmem(pllang, sizeof(pllang), W_JSON);
            });
            server.on("/lang/uk.lang", HTTP_GET, []() {
                sendProgmem(uklang, sizeof(uklang), W_JSON);
            });
            server.on("/lang/de.lang", HTTP_GET, []() {
                sendProgmem(delang, sizeof(delang), W_JSON);
            });
            server.on("/lang/it.lang", HTTP_GET, []() {
                sendProgmem(itlang, sizeof(itlang), W_JSON);
            });
            server.on("/lang/en.lang", HTTP_GET, []() {
                sendProgmem(enlang, sizeof(enlang), W_JSON);
            });
            server.on("/lang/fr.lang", HTTP_GET, []() {
                sendProgmem(frlang, sizeof(frlang), W_JSON);
            });
            server.on("/lang/in.lang", HTTP_GET, []() {
                sendProgmem(inlang, sizeof(inlang), W_JSON);
            });
            server.on("/lang/ko.lang", HTTP_GET, []() {
                sendProgmem(kolang, sizeof(kolang), W_JSON);
            });
            server.on("/lang/ro.lang", HTTP_GET, []() {
                sendProgmem(rolang, sizeof(rolang), W_JSON);
            });
            server.on("/lang/da.lang", HTTP_GET, []() {
                sendProgmem(dalang, sizeof(dalang), W_JSON);
            });
            server.on("/lang/ptbr.lang", HTTP_GET, []() {
                sendProgmem(ptbrlang, sizeof(ptbrlang), W_JSON);
            });
            server.on("/lang/cs.lang", HTTP_GET, []() {
                sendProgmem(cslang, sizeof(cslang), W_JSON);
            });
            server.on("/lang/tlh.lang", HTTP_GET, []() {
                sendProgmem(tlhlang, sizeof(tlhlang), W_JSON);
            });
            server.on("/lang/es.lang", HTTP_GET, []() {
                sendProgmem(eslang, sizeof(eslang), W_JSON);
            });
            server.on("/lang/th.lang", HTTP_GET, []() {
                sendProgmem(thlang, sizeof(thlang), W_JSON);
            });
        }
        // ================================================================
        #endif /* ifdef USE_PROGMEM_WEB_FILES */

        server.on("/lang/default.lang", HTTP_GET, []() {
            String lang = String(settings::getWebSettings().lang);
            if (!languageCodeSupported(lang.c_str())) lang = "en";

            bool sent = false;

            #ifdef USE_PROGMEM_WEB_FILES
            if (!settings::getWebSettings().use_spiffs) {
                if (lang == "hu") { sendProgmem(hulang, sizeof(hulang), W_JSON); sent = true; }
                else if (lang == "ja") { sendProgmem(jalang, sizeof(jalang), W_JSON); sent = true; }
                else if (lang == "nl") { sendProgmem(nllang, sizeof(nllang), W_JSON); sent = true; }
                else if (lang == "fi") { sendProgmem(filang, sizeof(filang), W_JSON); sent = true; }
                else if (lang == "cn") { sendProgmem(cnlang, sizeof(cnlang), W_JSON); sent = true; }
                else if (lang == "ru") { sendProgmem(rulang, sizeof(rulang), W_JSON); sent = true; }
                else if (lang == "pl") { sendProgmem(pllang, sizeof(pllang), W_JSON); sent = true; }
                else if (lang == "uk") { sendProgmem(uklang, sizeof(uklang), W_JSON); sent = true; }
                else if (lang == "de") { sendProgmem(delang, sizeof(delang), W_JSON); sent = true; }
                else if (lang == "it") { sendProgmem(itlang, sizeof(itlang), W_JSON); sent = true; }
                else if (lang == "en") { sendProgmem(enlang, sizeof(enlang), W_JSON); sent = true; }
                else if (lang == "fr") { sendProgmem(frlang, sizeof(frlang), W_JSON); sent = true; }
                else if (lang == "in") { sendProgmem(inlang, sizeof(inlang), W_JSON); sent = true; }
                else if (lang == "ko") { sendProgmem(kolang, sizeof(kolang), W_JSON); sent = true; }
                else if (lang == "ro") { sendProgmem(rolang, sizeof(rolang), W_JSON); sent = true; }
                else if (lang == "da") { sendProgmem(dalang, sizeof(dalang), W_JSON); sent = true; }
                else if (lang == "cs") { sendProgmem(cslang, sizeof(cslang), W_JSON); sent = true; }
                else if (lang == "es") { sendProgmem(eslang, sizeof(eslang), W_JSON); sent = true; }
                else if (lang == "th") { sendProgmem(thlang, sizeof(thlang), W_JSON); sent = true; }
            }
            #endif

            if (!sent) {
                if (!handleFileRead("/web/lang/" + lang + ".lang")) {
                    // Missing or unsupported language must never leave the request hanging.
                    #ifdef USE_PROGMEM_WEB_FILES
                    if (!settings::getWebSettings().use_spiffs) sendProgmem(enlang, sizeof(enlang), W_JSON);
                    else server.send(404, str(W_TXT), str(W_FILE_NOT_FOUND));
                    #else
                    server.send(404, str(W_TXT), str(W_FILE_NOT_FOUND));
                    #endif
                }
            }
        });

        server.on("/run", HTTP_GET, []() {
            // Only accept XHR requests from the web UI itself. Browsers cannot add this custom
            // header cross-origin without a CORS preflight (which this server never approves),
            // so a malicious page can't trigger commands with an <img>/link/form CSRF request.
            if (server.header("X-Requested-With") != "XMLHttpRequest") {
                addSecurityHeaders();
                server.sendHeader("Cache-Control", "no-store");
                server.send(403, str(W_TXT), String("Forbidden"));
                return;
            }

            // Cross-site protection: Origin/Referer must match this server's Host
            // authority exactly (host and port), not merely contain it as a substring.
            String host    = server.hostHeader();
            String origin  = server.header("Origin");
            String referer = server.header("Referer");

            if (!web_security::webSameOrigin(host.c_str(), origin.c_str(), referer.c_str())) {
                addSecurityHeaders();
                server.sendHeader("Cache-Control", "no-store");
                server.send(403, str(W_TXT), String("Forbidden"));
                return;
            }

            String input = server.arg("cmd");

            // Server-side allowlist of the CLI subset needed by the web UI. This
            // replaces the old prefix denylist, which could be bypassed with leading
            // whitespace or ";;" command chaining. File/flash primitives, raw packet
            // sends and dangerous file writes are never reachable over HTTP.
            if (!web_security::webCommandAllowed(input.c_str(), WEB_ALLOW_ATTACK_COMMANDS)) {
                addSecurityHeaders();
                server.sendHeader("Cache-Control", "no-store");
                server.send(403, str(W_TXT), String("Forbidden"));
                return;
            }

            cli.exec(input);
            server.sendHeader("Cache-Control", "no-store");
            server.send(200, str(W_TXT), str(W_OK).c_str());
        });

        server.on("/attack.json", HTTP_GET, []() {
            addSecurityHeaders();
            server.sendHeader("Cache-Control", "no-store");
            server.send(200, str(W_JSON), attack.getStatusJSON());
        });

        server.on("/ids.json", HTTP_GET, []() {
            addSecurityHeaders();
            server.sendHeader("Cache-Control", "no-store");
            server.send(200, str(W_JSON), ids.getStatusJSON());
        });

        server.on("/ids.log", HTTP_GET, []() {
            // Defense-in-depth: only expose the IDS log while the IDS is enabled.
            if (!ids.isEnabled()) {
                addSecurityHeaders();
                server.sendHeader("Cache-Control", "no-store");
                server.send(404, str(W_TXT), str(W_FILE_NOT_FOUND));
                return;
            }
            sendTextFile(IDS_LOG_PATH);
        });

        // state files written by the firmware in the LittleFS root (kept out of the generic file handler)
        server.on("/settings.json", HTTP_GET, []() {
            sendStateFile("/settings.json");
        });

        server.on("/scan.json", HTTP_GET, []() {
            sendStateFile("/scan.json");
        });

        server.on("/names.json", HTTP_GET, []() {
            sendStateFile("/names.json");
        });

        server.on("/ssids.json", HTTP_GET, []() {
            sendStateFile("/ssids.json");
        });

        // called when the url is not defined here
        // use it to load content from SPIFFS
        server.onNotFound([]() {
            if (!handleFileRead(server.uri())) {
                if (settings::getWebSettings().captive_portal) {
                    #ifdef USE_PROGMEM_WEB_FILES
                    sendProgmem(indexhtml, sizeof(indexhtml), W_HTML);
                    #else
                    if (!handleFileRead("/web/index.html")) server.send(404, str(W_TXT), str(W_FILE_NOT_FOUND));
                    #endif
                } else {
                    addSecurityHeaders();
                    server.sendHeader("Cache-Control", "no-store");
                    server.send(404, str(W_TXT), str(W_FILE_NOT_FOUND));
                }
            }
        });

        server.begin();
        routesRegistered = true;
        mode = wifi_mode_t::ap;
        radio::markAP(true);

        prntln(W_STARTED_AP);
        printStatus();
    }

    void stopAP() {
        if (mode == wifi_mode_t::ap) {
            wifi_promiscuous_enable(0);
            WiFi.persistent(false);
            WiFi.disconnect(true);
            wifi_set_opmode(STATION_MODE);
            prntln(W_STOPPED_AP);
            mode = wifi_mode_t::st;
            radio::markAP(false);
        }
    }

    void resumeAP() {
        if (mode != wifi_mode_t::ap) {
            mode = wifi_mode_t::ap;
            wifi_promiscuous_enable(0);
            WiFi.softAPConfig(ip, ip, netmask);
            WiFi.softAP(ap_settings.ssid, ap_settings.password, ap_settings.channel, ap_settings.hidden);
            prntln(W_STARTED_AP);
            radio::markAP(true);
        }
    }

    void update() {
        // serve the web UI whenever the AP is up; sniffing stops the AP anyway,
        // while AP-only scans keep it running (no reason to freeze the web server then)
        if ((mode == wifi_mode_t::ap) && !scan.isSniffing()) {
            server.handleClient();
            dns.processNextRequest();
        }
    }
}