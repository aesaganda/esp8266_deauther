# ESP8266 Deauther

<img src='https://deauther.com/img/logo.png' alt='Deauther Logo' width='200' />

**Scan for WiFi devices, block selected connections, create dozens of networks and confuse WiFi scanners.**

## New Documentation

Hi 👋  
Please visit [Deauther.com](https://deauther.com) for information about this project.  
Here are some quick links:

* [Buy](https://deauther.com/docs/buy)
* [Download](https://deauther.com/docs/download)
* [DIY Tutorial](https://deauther.com/docs/category/diy-tutorial)
* [Usage](https://deauther.com/docs/category/usage)
* [FAQ](https://deauther.com/docs/faq)

## Password

The default AP is `pwned` with the publicly documented password `deauther`.
**Change the password before using the device** (`set password <new-password>` + `save settings`, or via the Settings page) and do not expose the AP to untrusted clients.

The firmware does not send the AP password back over `/settings.json`, masks it in `get password` / `set password` serial output, and no longer echoes `set password` lines back over serial. See [SECURITY.md](SECURITY.md) for the threat model.

The Settings page shows a blank password field: leave it blank to keep the current password, or type a new one (8–64 characters) to change it.

## Local Documentation & Tests

- Serial commands (including the defensive IDS commands): [serialcommands.md](serialcommands.md)
- Settings reference: [settings.md](settings.md)
- Security notes and threat model: [SECURITY.md](SECURITY.md)
- Host unit tests (no Arduino toolchain needed):
  ```sh
  ./esp8266_deauther/test/run_tests.sh
  ```
  The runner compiles every `test_*.cpp` with `-Wall -Wextra -Werror`, runs it, and repeats the run under AddressSanitizer + UndefinedBehaviorSanitizer. Set `SANITIZE=0` to skip sanitizer builds. Covered areas: IDS decision logic, CRC32, time parsing, `SimpleList`, web command allowlist / same-origin matching, JSON escaping, and supported language codes.
- Generated web assets (gzip data + `webfiles.h`) are reproducible from the `web_interface/` sources with Python's standard library:
  ```sh
  python3 utils/web_converter/webConverter.py          # rebuild assets
  python3 utils/web_converter/webConverter.py --check  # CI: verify no drift and valid language JSON
  ```
- JavaScript syntax check: `for f in web_interface/js/*.js; do node --check "$f"; done`

## Web Assets

The web pages live in `web_interface/`. `esp8266_deauther/webfiles.h` and the `.gz` files under
`esp8266_deauther/data/web/` are **generated** from those sources; edit the sources and rebuild with
`python3 utils/web_converter/webConverter.py` instead of editing generated files by hand. The converter validates
every language JSON file, uses deterministic gzip settings and does not require third-party packages.

## Display Configuration

For 128x32 OLEDs define `DISPLAY_HEIGHT 32` in `A_config.h` (or via `-DDISPLAY_HEIGHT=32`); the firmware then uses a compact 3-row layout instead of the default 128x64 5-row layout.

## Web API Security

- `/run?cmd=...` accepts only **one** CLI command from the web UI's allowlist (`scan`, `save`, `select`/`deselect`,
  `remove` for scan/name/SSID entries, `add`/`replace` for SSIDs/names, `set`, `ids`, `enable/disable random`,
  `stop`, `stopap`, `reset`, `reboot`, and attack controls when enabled). Requests carrying a second command via `;;`
  or control characters are rejected with `403`, even inside quoted arguments.
- File/flash and diagnostic primitives (`format`, `write`, `delete`, `run`, `load`, `copy`, `rename`, `delay`, `rice`,
  `print`, `send`, `startap`, `draw`, ...) are **not reachable** from the web API. The old prefix denylist could be
  bypassed with leading whitespace or `;;` chaining; it has been replaced by the server-side allowlist in
  `esp8266_deauther/WebSecurity.h`.
- The UI quotes and escapes untrusted SSID/name values before building CLI commands, so a rogue AP's SSID cannot inject
  additional commands; the allowlist provides a second independent line of defence.
- `/run` requires `X-Requested-With: XMLHttpRequest` (blocks simple cross-site form/link/image CSRF) and an exact
  Origin/Referer authority match against the `Host` header (host and port). Requests without Origin/Referer (e.g.
  privacy-hardened browsers) rely on the custom header.
- The generic file handler only serves files below the configured web root (default `/web`); `/`, traversal sequences
  and backslashes are rejected, and `startap -p /` is refused. The IDS log is exposed read-only through `/ids.log`
  (when IDS is enabled), and state files (`/settings.json`, `/scan.json`, `/names.json`, `/ssids.json`) use dedicated
  `no-store` endpoints. `/settings.json` never contains the AP password.
- Responses include `X-Content-Type-Options: nosniff`, `X-Frame-Options: DENY`, `Referrer-Policy: same-origin` and a
  Content-Security-Policy with `frame-ancestors 'none'`, `base-uri 'none'` and `form-action 'self'`.
- Build with `-DWEB_ALLOW_ATTACK_COMMANDS=false` for a **defensive-only** deployment: scanning and IDS stay available,
  while attack start/stop commands from the web API are rejected (read-only `attack status` remains allowed).
- **Authentication:** the web API is protected only by the WPA2 PSK of the device's own AP plus the CSRF guards above.
  There is no user login or per-session token. Anyone who can join the AP has admin control; change the default
  password, keep the AP on a trusted network/bench, and see [SECURITY.md](SECURITY.md).

## Defensive IDS

While sniffing (`scan wifi` / packet monitor), the firmware can act as a defensive intrusion
detection sensor: it detects deauth/disassociation floods, beacon floods, probe request floods
and evil twin / rogue access points (same SSID on multiple BSSIDs, detected both from AP scans and passively from sniffed beacon frames). Alerts are printed to
serial, stored in `/ids.log`, exposed via `/ids.json`, shown on the OLED and indicated by the
alert LED. Control it with `ids [on/off/status/ack/log/clear]` and tune thresholds with `set idsDeauthThreshold|idsBeaconThreshold|idsProbeThreshold <n>`. Because the ESP8266 has a
single radio, sniffing temporarily stops the web access point; the mobile/web UI is available
again when the scan stops.

The web UI has a dedicated **IDS** page (next to Scan / Attack / Settings) that shows enabled/alerting state,
live rates, the last alert, per-type alert counts, thresholds and the alert log. `/ids.json` includes
`alertKind`, `lastAlertTime`, `deauthAlerts`, `beaconAlerts`, `probeAlerts` and `evilTwinAlerts` in addition to
the rates and counters. Alert de-duplication compares the alert kind (floods) or the normalized finding
(evil twins), so a fluctuating frame rate no longer inflates the alert count or re-arms an acknowledged alert.
Clearing the log also removes the rotated `.old` file.

## About this Project

This firmware allows you to easily perform a variety of actions to test 802.11 networks using an [ESP8266](https://www.espressif.com/en/products/socs/esp8266). It's also a great project for learning about WiFi, microcontrollers, Arduino, hacking and electronics/programming in general.  

The deauthentication attack is the main feature, which can be used to disconnect devices from their WiFi network.  
Although this denial-of-service attack is nothing new, a lot of devices are still vulnerable to it. Luckily this is slowly changing with more WiFi 6 enabled devices being used. But a lot of outdated WiFi devices remain in place, for example in cheap IoT hardware.
With an ESP8266 Deauther, you can easily test this attack on your 2.4GHz WiFi network/devices and see whether it's successful or not. And if it is, you know you should upgrade your network.

## Disclaimer

This project is a proof of concept for testing and educational purposes.  
Neither the ESP8266, nor its SDK was meant or built for such purposes. **Bugs can occur!**  

**Use it only against your own networks and devices!**  
Please check the legal regulations in your country before using it.  
We don't take any responsibility for what you do with this program.  