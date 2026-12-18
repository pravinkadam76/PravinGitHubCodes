# PocketGPT v2.12 — Hardware and connection diagnostics

## Hardware cross-check

Target: original M5Stack ATOM Echo (now named Atom Voice; product URL originally supplied by Pravin), **not** Atom EchoS3R or an ATOM Echo Base. The user's upload log detected ESP32-PICO-D4 rev 1.1. The official product specifications identify an ESP32-PICO-D4 dual-core 240 MHz SoC, 4 MB flash, 2.4 GHz Wi-Fi, SPM1423 PDM mic, NS4168 I2S amplifier / 0.8 W speaker, SK6812 RGB LED, and front button. Firmware assumes no PSRAM. Hardware verified against documentation, not physically bench-tested.

| Function | GPIO / configuration |
|---|---|
| PDM microphone data | 23 |
| PDM clock / speaker word select | 33 (shared) |
| Speaker bit clock | 19 |
| Speaker data | 22 |
| SK6812 RGB | 27 |
| Button | 39, active low, input only |

Use I2S controller 0: capture 16 kHz, signed 16-bit mono PDM converted to PCM; then uninstall the recording driver and switch to I2S playback at 24 kHz, duplicate mono PCM into left/right slots. The original M5Stack example uses the shared clock and sequential mic/speaker modes. No external use of GPIO 19/22/23/33. M5Stack warns against DC, continuous white noise and full-scale square waves; v2.7 uses a 300-ms faded 600 Hz sine tone with a maximum peak of ~13% PCM, further scaled by the selected volume, and a DC-blocking filter for spoken replies, with configurable 75% default gain. These are conservative engineering choices, not a hardware qualification or speaker-power measurement.

Official documentation:
- https://shop.m5stack.com/products/atom-echo-smart-speaker-dev-kit
- https://docs.m5stack.com/en/atom/Atom_Voice
- https://github.com/m5stack/M5-ProductExampleCodes/blob/master/Core/Atom/AtomEcho/Arduino/EchoSTT/EchoSTT.ino
- https://developers.openai.com/api/reference/resources/realtime/client-events
- https://developers.openai.com/api/reference/resources/realtime/server-events

## Upgrade without losing settings

1. Unzip this into a fresh folder; open PocketGPT/PocketGPT.ino.
2. Keep existing ESP32 core 2.0.17 and the exact external libraries specified in START_HERE.md. No additional external library is needed. You do not need to download or reinstall already-installed versions. Keep your working ESP32-PICO-D4 board setting, 4 MB flash, default partition scheme, no PSRAM and upload speed 115200.
3. Set **Erase All Flash Before Sketch Upload = Disabled**; keep the same partition scheme. Upload. The NVS namespace and setup password are unchanged; a new versioned profile migrates the v2.1-v2.3 credential record and adds voice settings. Do not use erase-all. Never publish your API key.
4. Open Serial Monitor at 115200. If the boot message was missed, power-cycle. Confirm PocketGPT v2.12 in the serial log.

## Direct TLS transport (retained from v2.3)

The v2.2 log showed successful PDM recording, NTP and DNS, but no confirmed WebSocket upgrade. In v2.3 the default transport uses WiFiClientSecure directly and implements the bounded RFC6455 upgrade and frame exchange. It logs the validated TLS connection separately from the actual HTTP upgrade status, validates the response's Sec-WebSocket-Accept hash, uses per-frame random masking, responds to ping, handles text fragments, and does not automatically resend a generated turn. This avoids relying on the previous WebSockets library for connection setup. No insecure mode. The original library remains a selectable comparator (set USE_DIRECT_WEBSOCKET=0 in config.h and recompile). The WebSockets library is still included for its callback types and legacy option. Both implementations use the existing model, NVS credentials, mic and speaker code.

The direct client's TCP timeout is 15 seconds, TLS handshake timeout 20 seconds and HTTP header read deadline 15 seconds. The exact total elapsed time can exceed a single timeout due to blocking calls in the underlying ESP32 network stack. The direct client rejects unnegotiated extensions and unsupported binary frames, which are not required by the JSON Realtime protocol. The maximum inbound frame/assembled text event remains 48 KiB; larger messages or a shortage of contiguous heap still fail explicitly.

## First tests, in this order

When idle, send each command by typing the specified single letter into the Serial Monitor input and clicking Send (any line-ending option is fine). Wait for each test to finish. Keep the device near you and don't start a voice turn until it is idle.

- **p**: independent HTTPS GET of the configured Realtime model metadata. Prints TLS status and HTTP code without submitting inference input or exposing the key. HTTP 200 is not proof of generation credits; 401 suggests authentication; 403/404 may indicate model permission/access.
- **h**: report RAM, largest free block, Wi-Fi signal/status, actual flash and PSRAM.
- **t**: play a short soft tone locally, with no API. An I2S success message confirms samples were delivered to the driver; your ears must verify speaker output.
- **m**: capture microphone for two seconds and report sample count, peak and mean absolute amplitude. Speak near the mic. No data is saved or uploaded.
- **c**: establish an authenticated TLS WebSocket, wait for session.created and session.updated, then close without submitting a question or requesting generation. This can isolate connection/session issues, but does not conclusively test generation credits or audio.
- After the tests, hold the button for 2–3 seconds, say "Can you introduce yourself?" and release. One turn is submitted at a time; a failed turn is not automatically re-submitted, avoiding accidental duplicate API charges.

## What the stages mean

| Last stage / error | Interpretation |
|---|---|
| NTP | Time sync needed before certificate checking |
| DNS | DNS or internet reachability |
| HTTPS_TLS / HTTPS_MODEL_GET | Standalone TLS certificate validation and model metadata authentication |
| WSS_CONNECT / TLS / UPGRADE | Direct transport prints TLS result and HTTP 101/401/403/404/429/etc.; 101 plus verified accept hash confirms WebSocket negotiation |
| SESSION_CREATED | Waiting for initial server event |
| SESSION_UPDATE | Session configuration or acknowledgement |
| AUDIO_CLEAR | Server did not acknowledge clearing old input |
| AUDIO_UPLOAD | File read, base64, send or connection failure |
| AUDIO_COMMIT | Server did not acknowledge end of recording |
| RESPONSE | Model response, API error code, decoding, or storage |
| PLAYBACK | Speaker I2S or file playback issue |

A 15–30 second amber-light interval by itself could not distinguish among connection, session or commit timeouts in v2.1. This release prints elapsed time, disconnect notifications and free RAM at the stages. No authorization header, API key, full server payload or transcript is printed. The existing setup-hotspot password is intentionally printed when opening the physical setup portal; redact it if sharing logs. The connection and acknowledgement timeouts have increased modestly, and handshake reconnection may be attempted before a session is created, but no paid response is retried automatically. TLS certificate verification remains enabled.

## Validation and outstanding limitations

The device uses flash buffering for the question, and uses a bounded RAM ADPCM queue for the response when enough heap is available (flash-buffered fallback when low on heap). Audio decoding now uses a 768-byte scratch buffer instead of 12,288 bytes (11,520 fewer static bytes, before the other changes); actual peak TLS/WebSocket heap must still be measured. The 12-second question limit remains; reply playback cap is now 12/18/24 seconds, depending on the selected preset. Output is decoded after receipt of the JSON WebSocket event; oversized frames can still exceed device/library limits. Wi-Fi connectivity and API authentication are not substitutes for confirming physical microphone and speaker function.

Existing credential tests and source/schema checks can be run without touching credentials. No Arduino toolchain or hardware is available in this preparation environment, so **v2.12 has not been compiled, flashed or tested against the live API** in this environment. The user confirmed that v2.7 worked on the ATOM Echo but reported slow responses. This build keeps the v2.11 RAM player and adds a persistent microphone mute. Solid red means muted. See README.md for verification. No live paid request was made in preparation. Credentials remain in unencrypted ESP32 NVS; use a dedicated restricted project key and configure the portal privately.

If compilation succeeds, send the serial log from the p/c/h/t/m tests and one short push-to-talk turn, with any secrets removed. If compilation fails, send the complete compiler output.

Host-side verification: compile and run `g++ -std=c++11 tests/ws_wire_test.cpp -o ws_wire_test && ./ws_wire_test` to exercise the client frame header and masking code against RFC6455 examples. This does not exercise TLS, the ESP32 Arduino SDK, or a live WebSocket.

## Portal tests

See README.md for the live speaker slider test and Save & Test API. Host-side tests: `g++ -std=c++11 -I tests/mocks tests/profile_portal_test.cpp -o profile_portal_test && ./profile_portal_test`. Mocks are test-only, outside the Arduino sketch; they are not installed as libraries.

## Model access and LAN dashboard

HTTP 101 followed by model_not_found at SESSION_CREATED means the TLS/WebSocket transport succeeded but the selected Realtime model is not accessible to this key/project. Choose a permitted model in the dashboard or setup page, save, and run the connection check. See README.md for model access instructions. Do not assume additional billing or a new API key alone will resolve it.

Run `g++ -std=c++11 -I tests/mocks tests/lan_dashboard_test.cpp -o lan_dashboard_test && ./lan_dashboard_test` to test mocked routing and model persistence. The host mocks do not validate actual Digest authentication, mDNS, driver timing or hardware.

## Wake-word and OLED tests

See WAKE_WORD_AND_OLED.md for instructions and important limitations. Run `g++ -std=c++11 -O2 tests/wake_core_test.cpp -o wake_core_test && ./wake_core_test` and `g++ -std=c++11 -I tests/mocks tests/oled_test.cpp -o oled_test && ./oled_test`. The host tests use synthetic audio/mocked I2C and cannot establish ESP32 timing or actual keyword accuracy.

## v2.7 wake detection diagnostics

See WAKE_TROUBLESHOOTING.md for the local-only test and interpreting wake detector status. The reason a particular user missed recognition is not yet established; these changes address several plausible sources. The voice detector is a speaker-dependent prototype, not a neural ASR model.

## v2.12 response latency
See LATENCY_TEST.md for first PCM, first speaker data, response.done and total playback timing. The RESPONSE stage now includes streaming speaker writes. The response.done timestamp is local receipt, which can be delayed by queue backpressure.

## Compilation: mbedtls_sha1_ret not declared

The retained v2.8.1 hotfix supports the renamed SHA-1 function in Mbed TLS 3.x without weakening WebSocket or TLS validation. In Arduino IDE Boards Manager, search esp32 by Espressif Systems and install/select 2.0.17 for the complete firmware. The newer API compatibility branch was host-tested; the full 3.x toolchain/hardware is not qualified. Duplicate-library messages are not the cause of this error, but check pinned versions in verbose output.

## v2.12 startup latency diagnostics

The [BOOT] reset_reason=<number> esp32_core=... log helps diagnose an unexpected restart during TLS. [WARMUP] READY after ... ms means the secure session is already configured. No audio or generation is submitted by warmup. If FAILED the normal idle loop resumes; no startup retry loop. Preconnect skips fault-related resets. Voice turns report session setup/reuse, audio clear, upload, commit, first PCM/speaker and completion separately. If a boot banner actually reappears right after TLS Connecting, capture the entire serial output including reset reason; do not assume it is just slow networking.

## Playback diagnostics

See LATENCY_TEST.md for [AUDIO], [RAM], manual b comparison and full buffering. The Atom VoiceS3R uses a different chip and audio system. See https://docs.m5stack.com/en/core/Atom_VoiceS3R for that model.
