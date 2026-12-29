# Security Notes

This firmware is a Wi-Fi testing/education tool with a web interface and a serial CLI. It is
**not** designed to be exposed to untrusted networks or users. This document describes the
security model, the protections added to the firmware, and the remaining risks you should know
about before deploying it.

## Threat model

| Actor | Trust level | Notes |
| --- | --- | --- |
| Physical owner with serial/USB access | Fully trusted | Serial CLI can run any command, including file and flash operations. |
| Client that knows the device's WPA2 AP password | Admin | The web interface gives full control of scanning, settings and (by default) attacks. |
| Random Wi-Fi client / nearby attacker | Untrusted | Must not be able to reach dangerous web commands, read credentials, or inject script. |
| Malicious web page opened in the admin's browser | Untrusted | Must not be able to trigger state-changing requests (CSRF) or frame the UI. |
| Malicious/rogue AP advertising crafted SSIDs | Untrusted input | SSIDs, device names and IDs from scans are treated as hostile text throughout the UI and firmware. |

## What the firmware does to protect the web surface

- **Server-side command allowlist** (`esp8266_deauther/WebSecurity.h`). `/run?cmd=...` only accepts the small
  subset of CLI commands the web UI needs. Dangerous primitives (`format`, `write`, `delete`, `run`, `load`,
  `copy`, `rename`, `delay`, `rice`, `print`, `send`, `startap`, `draw`, ...) are unreachable. Requests with
  command chaining (`;;`), control characters or trailing arguments on fixed-arity commands are rejected with
  `403`.
- **Input escaping in the UI** (`quoteArg()` in `web_interface/js/site.js`). Untrusted values are quoted and
  escaped (backslashes, quotes, semicolons, line breaks), so a scanned SSID like `x";;format;;` is stored as
  text and never split into separate CLI commands. The allowlist is a second line of defence.
- **CSRF guards**. `/run` requires `X-Requested-With: XMLHttpRequest` and an exact Origin/Referer authority check
  against the `Host` header (host + port). These stop cross-site forms, links, images and frames; they are
  *not* authentication.
- **Response headers**. `X-Content-Type-Options: nosniff`, `X-Frame-Options: DENY`, `Referrer-Policy: same-origin`
  and a Content-Security-Policy with `frame-ancestors 'none'`, `base-uri 'none'` and `form-action 'self'` are
  sent on UI/API responses. Inline event handlers are still used by the existing UI, so `script-src` keeps
  `'unsafe-inline'`; the policy focuses on framing/base/form isolation rather than XSS-hardening.
- **No file writes from the web API**. Path traversal is rejected, the web root must be a subdirectory (never
  `/`), and the generic file handler only serves files under that root. State files are served by dedicated
  `no-store` endpoints; `/ids.log` is readable only while IDS is enabled.
- **Credential handling**. `/settings.json` never includes the AP password. The Settings page renders a blank
  password field; leaving it empty keeps the current password. `get password` and `set password` serial output
  are masked, and `set password` lines are not echoed.
- **JSON correctness**. SSIDs, vendor names, device names and IDs are escaped with an RFC 8259-correct escaper
  (`JsonEscape.h`), including control characters. The UI wraps every `JSON.parse` in `try/catch` and shows an
  error instead of breaking.
- **Defensive-only builds**. Compile with `-DWEB_ALLOW_ATTACK_COMMANDS=false` to reject attack start/stop commands
  from the web API while keeping scanning, IDS and read-only attack status available.

## Remaining risks

1. **The AP password is the only authentication.** There is no user login, session token or per-request secret.
   Anyone who joins the AP can call `/run` and change settings. The default AP `pwned` / password `deauther` is
   publicly documented; **change it before use**. The default captive portal and web interface make the device
   easy to find.
2. **No TLS.** HTTP traffic (including session/command data) is unencrypted on the local Wi-Fi link. Do not use the
   web interface over untrusted networks.
3. **Physical/serial access is fully trusted.** Anyone with a USB cable can run arbitrary CLI commands; do not
   leave the device powered and connected in an untrusted location.
4. **Single radio.** Sniffing/IDS temporarily takes the AP down; this is expected behaviour and not a security
   boundary.
5. **XSS surface remains broad by design.** The UI still uses inline event handlers and `innerHTML` with escaped
   text. Content-Security-Policy does not block inline scripts because the UI relies on them. Report any escaping
   gap as a security issue.
6. **IDS is detection, not prevention.** Alerts are best-effort, can have false positives (e.g. mesh/repeater
   networks sharing an SSID) and false negatives (channel hopping, hidden SSIDs, missed frames). The alert log is
   bounded and rotated; it is not a tamper-proof audit trail.
7. **Stored settings**. Settings are saved in EEPROM with a magic number and CRC32; corruption triggers a reset to
   defaults. The CRC detects accidental corruption, not tampering.

## Recommended deployment

- Run the device on a bench or isolated lab AP, not on a production network.
- Change the AP SSID/password immediately; use a unique, strong password (8–64 characters).
- Consider disabling the captive portal and hiding the AP if you do not need them.
- Use a separate network or power the device down when not testing.
- For monitoring-only deployments, build with `-DWEB_ALLOW_ATTACK_COMMANDS=false` and leave `IDS_ENABLED=true`.
- Review `ids.log`/IDS alerts over serial; do not expose the device's AP to guests.

## Reporting

Please open a private security advisory (or contact the maintainer of your fork) for vulnerabilities rather than
publishing exploit details. Include firmware commit, build flags/board, reproduction steps and whether serial
access is required. Host-side tests for command policy, JSON escaping and origin matching live in
`esp8266_deauther/test/` and can be run with `./esp8266_deauther/test/run_tests.sh`.