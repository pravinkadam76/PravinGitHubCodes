# PocketGPT v2.3 - Standalone with Wi-Fi configuration portal

**Existing v2.1 users:** follow `DIAGNOSTICS.md` for the in-place upgrade and local serial tests.

**Pinned dependency preparation:** Read `START_HERE.md` first. The ZIP download scripts obtain the exact upstream library archives; actual library ZIPs are not included in the preparation package.

Original M5Stack ATOM Echo (ESP32, not EchoS3R or Echo Base). No runtime PC, Raspberry Pi, Python server or phone app. USB power and 2.4 GHz Wi-Fi with internet are required. Push-to-talk and direct OpenAI Realtime WSS audio remain; v2.3 preserves diagnostic stages and local mic/speaker tests, and adds a direct TLS WebSocket client plus a model metadata HTTPS probe. No key or Wi-Fi credentials in source code.

## Install once

1. Revoke the previously exposed OpenAI API key at https://platform.openai.com/api-keys and generate a new project key. Configure API billing, usage alerts and permissions.
2. In Arduino IDE 2.x, install **esp32 by Espressif Systems 2.0.17**. Add https://espressif.github.io/arduino-esp32/package_esp32_index.json in Preferences if needed. Install **WebSockets by Markus Sattler (2.6.1)**, **ArduinoJson 6.21.5** and **Adafruit NeoPixel (1.12.5)**. These are intended versions, not a verified build matrix. WebServer, DNSServer, Preferences, LittleFS and WiFi are provided by the ESP32 core; WiFiManager is not necessary.
3. Open `PocketGPT/PocketGPT.ino`. Choose M5Stack-ATOM (or ESP32 Dev Module), 4 MB flash, PSRAM disabled, default 4 MB partition with approximately 1.5 MB SPIFFS/LittleFS (minimum data partition size 929 KiB). Upload speed 115200. No editing `config.h` is needed for credentials. Back up prior firmware/data before flashing. First mount of a blank/unreadable LittleFS partition may format it.
4. Upload over USB. Open Serial Monitor at 115200. The first boot opens a WPA2-protected setup hotspot. Note its SSID (`PocketGPT-Setup-XXXX`) and unique 16-character setup Wi-Fi password shown in Serial Monitor. Store the password securely. It is randomly generated and saved in NVS, and reused when setup mode is reopened. If you missed it, reopen setup at power-on while connected to Serial Monitor. No PC is required after initial flashing and obtaining this setup password.

## First setup from your phone

1. Connect to the PocketGPT setup SSID using the setup password (not your home Wi-Fi password). Keep connected even if the phone reports no internet. The captive portal may pop up automatically; otherwise open **http://192.168.4.1/** in your browser. Use HTTP, not HTTPS, for this isolated local page. Disable mobile data/VPN temporarily if your phone routes away from the setup hotspot.
2. Enter your 2.4 GHz network SSID and Wi-Fi password. SSID: 1-32 bytes; WPA passphrase: 8-63 printable ASCII characters (64-character raw hexadecimal PSKs are not supported). Select the open-network checkbox only for an intentionally passwordless Wi-Fi network.
3. Enter your NEW OpenAI API key. Key must begin `sk-`, be 20-512 printable non-space ASCII characters. This is a format check, not a live authentication check.
4. Tap **Save & Restart**. Settings are committed together as a versioned NVS record. The setup hotspot closes, the device restarts and connects in station mode. Reconnect the phone to normal Wi-Fi. Green LED means Wi-Fi is connected, not that the API key has been authenticated. The first question tests the key.
5. Hold the front button to speak, release to submit, then listen. Device now runs independently from USB power or a power bank.

## Change Wi-Fi or API key later

1. Unplug USB power. Hold the front button while reconnecting power. Keep held for at least 3 seconds after boot, then release when amber. (Allow a little extra time for bootloader.) This is different from holding the button during normal operation, which records audio.
2. Connect your phone to the same PocketGPT setup hotspot using its saved setup password. Visit http://192.168.4.1/.
3. The saved SSID is shown. Neither saved password nor saved API key is ever sent back to the browser. Leave API key blank to keep it. Leave Wi-Fi password blank to keep an existing password only if the SSID is unchanged. For a different SSID, enter its password or explicitly select open network. Re-enter the current Wi-Fi password if changing from an open network to a protected one.
4. Save & Restart. No reflash needed. If the new network cannot be joined within 25 seconds at boot, the setup hotspot opens again. A continuous 45-second runtime Wi-Fi outage also opens setup once per outage; if you do not use it, reconnect attempts resume after timeout. Setup closes after 10 minutes without a successful save; if no configuration exists, press and release the button to reopen or power-cycle. If credentials exist, hold button at power-on to reopen at any time. The portal does not stay running on your home LAN.

## LED guide

- Amber (first boot / setup): configuration hotspot active. Amber also means processing a question during regular operation.
- Teal: connecting/reconnecting to Wi-Fi.
- Green: connected and ready for push-to-talk.
- Blue: recording, 0.25-12 seconds.
- Purple: playing spoken AI response (up to 18 seconds).
- Flashing red: recording/network/API error. Solid red: unconfigured after portal timeout, storage problem, or 50-turn per-boot limit. Restart to reset local turn limit.

## Security / design limits

- Portal is WPA2-protected AP-only, one connected station maximum, with a random password, per-session anti-CSRF token, IP Host check, POST submission, escaped SSID and no-store response headers. It is not a public web service and closes after 10 minutes or save. The local configuration webpage uses HTTP within the password-protected hotspot; this is not application-layer TLS. Configure privately. Never share the setup password. Revoke the API key if the device is lost.
- Secrets reside in ordinary NVS, **not encrypted storage**; someone with physical access or malicious firmware could extract them. NVS changes are not secure erasure. OpenAI recommends against storing long-lived API keys on client devices: https://help.openai.com/en/articles/5112595-best-practices-for-api-key-safety. A backend issuing short-lived tokens is the preferred production security architecture, but intentionally excluded for standalone operation. Use a dedicated project key, restrict permissions where supported, and set usage alerts/rate limits. The 50-turn per-boot limit is not a hard spend cap.
- OpenAI network traffic uses certificate-validated TLS (bundled public roots; no insecure fallback), with NTP clock sync. Audio is sent to OpenAI. Filesystem buffers recordings and output; audio files are removed after turns but not securely erased. Context is retained only in an active Realtime session and can reset after errors/disconnect/reboot/40 minutes. No wake word, permanent memory, or live web search. Configuration portal is disabled while normal voice mode runs.
- Default model and voice are inherited from v2.0 (`gpt-realtime-2.1-mini`, `marin`); adjust non-secret settings in config.h if the project does not support the model or the API changes. The key is read from NVS at runtime and used in the TLS Authorization header, never printed to Serial Monitor. The separate setup hotspot password IS printed in setup mode, intentionally.

## Hardware / API

Original ATOM Echo: button GPIO39, RGB GPIO27, mic PDM data GPIO23/clock GPIO33, speaker GPIO19 BCLK/GPIO33 LRCLK/GPIO22 data. 16 kHz recording, 24 kHz resampled upload and playback. Direct WSS endpoint `api.openai.com/v1/realtime`. Legacy ESP32 I2S driver, LittleFS audio buffers, ArduinoJson filtered events. Official hardware docs https://docs.m5stack.com/en/atom/atomecho. Realtime docs https://developers.openai.com/api/docs/guides/realtime-conversations. ESP32 Wi-Fi docs https://docs.espressif.com/projects/arduino-esp32/en/latest/libraries/wifi.html.

## Validation status

Host-side C++ credential validation tests passed (SSID length, password length, open network, API prefix/whitespace, header-injection rejection, corrupt/old record). Run locally using `g++ -std=c++11 tests/credentials_test.cpp -o credential_test && ./credential_test`. Firmware not compiled in Arduino toolchain in this environment; no device or live API test. Captive portal behavior, NVS persistence, actual Wi-Fi fallback, I2S and WebSocket memory usage require hardware verification. No real API key included or used. See DIAGNOSTICS.md for v2.3 tests, hardware cross-check and limitations. If the device fails to connect, check Wi-Fi frequency, credential spelling, API billing, model access and NTP/TLS trust roots. If you need a complete factory reset, use Arduino's Erase All Flash Before Sketch Upload setting (destructive; also changes the setup password and removes previous credentials/audio filesystem).
