# PocketGPT v2.4 - Personal settings edition

For the original M5Stack ATOM Echo, now called Atom Voice (ESP32-PICO-D4, 4 MB flash; not EchoS3R or Echo Base). Your v2.3 voice-to-voice connection worked on this device. v2.4 preserves that direct TLS WebSocket transport and adds a password-protected settings portal with adjustable voice/audio, volume default 75%, and local/online tests.

## Upgrade from v2.3

1. Extract the project. Open `PocketGPT/PocketGPT.ino` in Arduino IDE.
2. Keep the same settings that worked for your device: **ESP32 Dev Module**, ESP32 core **2.0.17**, 4 MB flash, default partition scheme, PSRAM disabled, upload speed 115200. Do not change the partition scheme. The detailed length preset requires at least 1,217,536 bytes of LittleFS capacity; your v2.2 log reported 1,441,792 bytes, which satisfies this.
3. Keep the existing external libraries: WebSockets 2.6.1, ArduinoJson 6.21.5, Adafruit NeoPixel 1.12.5. **No additional libraries or PC service are required.**
4. Ensure **Erase All Flash Before Sketch Upload = Disabled**. Compile and upload. The original NVS credentials are migrated into a new combined profile with default 75% volume (no erase). The previous profile and setup-hotspot password are preserved for rollback.
5. Check Serial Monitor at 115200 for `PocketGPT v2.4` and `[SETTINGS] volume=75%` on the first upgrade. The normal LED should become green after Wi-Fi joins.

If upgrading after you manually changed the v2.3 compile-time volume, the new initial saved value is still 75%. Once you save a new setting, that saved value wins over the default.

## Open the configuration page

1. Disconnect power. Hold the front button while reconnecting power, and keep it held for at least three seconds after the sketch starts. Release when amber.
2. Connect your phone to `PocketGPT-Setup-XXXX`, using the same per-device setup password generated during the original setup. If forgotten, view it in Serial Monitor at 115200 while setup mode is active. Do not share this password. If the phone reports no internet, choose to stay connected.
3. Browse to **http://192.168.4.1/** (use HTTP, not HTTPS). If the automatic captive portal does not support JavaScript, use a regular browser on the same hotspot.
4. Adjust the fields below and choose **Save & Restart**. Wi-Fi and API key blanks retain the saved secrets when appropriate (Wi-Fi password only if the SSID is unchanged; the checkbox indicates an intentionally open network).

| Setting | Default | Options |
|---|---|---|
| Assistant name | PocketGPT | Up to 32 UTF-8 bytes; no control characters or surrounding spaces |
| Speaker volume | **75%** | 0-100%, adjust down if speech distorts; 0 mutes |
| Microphone sensitivity | 2x | 1x, 2x, 3x, 4x; use lower gain if recording clips |
| Voice | marin | alloy, ash, ballad, coral, echo, sage, shimmer, verse, marin, cedar |
| Response length | Balanced | Short (~18 words / up to 12 s); Balanced (~35 words / up to 18 s); Detailed (~50 words / up to 24 s) |
| Wi-Fi SSID/password and API key | Saved credentials on upgrade | Change when necessary |

Word/response limits are instructions and playback caps, not guarantees of exact AI answer duration. Longer output can be clipped. A new session uses any newly selected voice/name/length. There is no always-running HTTP server in normal station mode.

### Test speaker

Move the volume slider and tap **Test speaker**. A short, low-amplitude 600 Hz sine tone is sent through the onboard speaker at the chosen digital volume. It does not save the slider, connect to OpenAI, or play full-scale noise; you can hear whether the speaker works and adjust the value before saving. A zero-percent test is muted. The digital gain is not a measurement of acoustic loudness or amplifier power.

### Save & Test API

This button saves the complete form first, then shuts down the AP, DNS listener and web server. PocketGPT briefly connects to your chosen Wi-Fi as a station and establishes an authenticated Realtime session with the selected voice. It does not submit audio or request generation. The same private hotspot comes back after the check (allow up to several minutes in case of network timeouts). Your mobile may need to reconnect manually. Visit http://192.168.4.1 again to read the PASS/FAIL result. Then choose **Save & Restart** to resume normal voice operation. This session check does not guarantee generation credits, and it does not test speaker playback of API-generated speech.

Incorrect Wi-Fi, an invalid key, model permission or network errors are reported on the restored portal. The configuration is never served on the home Wi-Fi during the test. If connectivity fails before the portal returns, power-cycle while holding the button to reopen setup. The portal timeout remains ten minutes of operation; a completed API test starts a fresh ten-minute setup window.

## First installation (if no configuration exists)

Install the three pinned dependencies with Library Manager or the download scripts (START_HERE.md); install ESP32 core 2.0.17. Upload once, capture the randomly generated setup hotspot name and password in Serial Monitor, connect a phone to it, and follow the configuration page. Use a 2.4 GHz Wi-Fi or phone hotspot. Revoke any previous key exposed in chat; make a dedicated replacement at https://platform.openai.com/api-keys and configure billing in the correct organization.

## Normal operation

Power from USB or a power bank; no PC, Raspberry Pi, phone app or gateway required. Green = Wi-Fi connected, blue = press and hold to record up to 12 seconds, amber = processing or setup, purple = playback, flashing red = failure. Keep the button held while speaking and release to submit. Hold at power-on to return to the configuration portal. In the event of Wi-Fi failure at boot or prolonged disconnect, setup mode can reopen automatically.

## Security and persistence

The versioned profile is committed as one NVS record (`profile2`) for the credentials plus the audio/assistant preferences; corrupt records prompt setup rather than silently reverting. Legacy `settings` is retained when migrating, so a rollback to v2.3 can still read the credentials from before the upgrade (subsequent v2.4 edits only update the new record). Neither record is encrypted storage. Do not share the device or configured firmware; physical extraction remains possible. Revoke keys you rotate or stop using. The private setup AP is WPA2-protected, one connection, with CSRF/Host validation, no-cache responses, escaped display fields and a nonce-restricted local script. Saved Wi-Fi passwords and secret keys are never rendered. Setup uses HTTP inside the isolated protected hotspot, not client-side HTTPS. OpenAI connections retain TLS certificate verification. Audio buffers are temporary LittleFS files deleted after a turn, not securely erased. Session context is temporary. Direct device use of a long-lived API key is a private prototype tradeoff; OpenAI recommends a backend for production keys. API billing is separate from ChatGPT subscription limits.

## Validation status

The actual v2.4 settings header and portal rendering/form handling have been exercised using host-side C++ mocks (legacy migration, defaults, persistence, failure handling, validation, escaped HTML, secret non-disclosure, CSRF rejection, speaker route and AP-to-STA-to-AP test transition). The credential and RFC6455 wire-format tests from the prior version also pass. These tests do not reproduce ESP32 flash, network, web server or audio timing. No Arduino toolchain, hardware or live API was available here for full embedded compilation and testing. Test on your device with Erase All Flash disabled. See DIAGNOSTICS.md for test commands and limitations.

Official references: https://docs.m5stack.com/en/atom/Atom_Voice and https://developers.openai.com/api/docs/guides/realtime-conversations.
