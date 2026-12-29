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

The password for `pwned` is `deauther`

## Local Documentation & Tests

- Serial commands (including the defensive IDS commands): [serialcommands.md](serialcommands.md)
- Settings reference: [settings.md](settings.md)
- Host unit tests (no Arduino toolchain needed):
  ```sh
  cd esp8266_deauther/test
  g++ -std=c++11 -Wall -Wextra -Werror test_ids_logic.cpp -o test_ids_logic && ./test_ids_logic
  g++ -std=c++11 -Wall -Wextra -Werror test_checksum.cpp -o test_checksum && ./test_checksum
  g++ -std=c++11 -Wall -Wextra -Werror test_time_util.cpp -o test_time_util && ./test_time_util
  g++ -std=c++11 -Wall -Wextra -Werror test_simplelist.cpp -o test_simplelist && ./test_simplelist
  ```

## Display Configuration

For 128x32 OLEDs define `DISPLAY_HEIGHT 32` in `A_config.h` (or via `-DDISPLAY_HEIGHT=32`); the firmware then uses a compact 3-row layout instead of the default 128x64 5-row layout.

## Web API Security

- `/run?cmd=...` only accepts same-origin XHR requests carrying the `X-Requested-With: XMLHttpRequest` header (set automatically by the web UI). Simple cross-site CSRF requests via links, forms or images are rejected with `403`.
- Dangerous file/flash primitives (`format`, `write`, `delete`, `run`, `load`, `copy`, `rename`, `delay`, `rice`) are refused from the web API.
- The generic file handler only serves files inside the `/web` asset directory; state files (`/settings.json`, `/scan.json`, `/names.json`, `/ssids.json`) are exposed through dedicated no-store endpoints, and logs/autostart files are not downloadable over HTTP.

## Defensive IDS

While sniffing (`scan wifi` / packet monitor), the firmware can act as a defensive intrusion
detection sensor: it detects deauth/disassociation floods, beacon floods, probe request floods
and evil twin / rogue access points (same SSID on multiple BSSIDs, detected both from AP scans and passively from sniffed beacon frames). Alerts are printed to
serial, stored in `/ids.log`, exposed via `/ids.json`, shown on the OLED and indicated by the
alert LED. Control it with `ids [on/off/status/ack/log/clear]` and tune thresholds with `set idsDeauthThreshold|idsBeaconThreshold|idsProbeThreshold <n>`. Because the ESP8266 has a
single radio, sniffing temporarily stops the web access point; the mobile/web UI is available
again when the scan stops.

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