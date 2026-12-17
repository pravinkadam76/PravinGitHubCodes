# PocketGPT v2.2 - ATOM Echo diagnostic release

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

Use I2S controller 0: capture 16 kHz, signed 16-bit mono PDM converted to PCM; then uninstall the recording driver and switch to I2S playback at 24 kHz, duplicate mono PCM into left/right slots. The original M5Stack example uses the shared clock and sequential mic/speaker modes. No external use of GPIO 19/22/23/33. M5Stack warns against DC, continuous white noise and full-scale square waves; v2.2 uses a 300-ms faded 600 Hz sine tone at about 8% PCM peak for the test and a DC-blocking filter/35% default digital gain for spoken replies. These are conservative engineering choices, not a hardware qualification or speaker-power measurement.

Official documentation:
- https://shop.m5stack.com/products/atom-echo-smart-speaker-dev-kit
- https://docs.m5stack.com/en/atom/Atom_Voice
- https://github.com/m5stack/M5-ProductExampleCodes/blob/master/Core/Atom/AtomEcho/Arduino/EchoSTT/EchoSTT.ino
- https://developers.openai.com/api/reference/resources/realtime/client-events
- https://developers.openai.com/api/reference/resources/realtime/server-events

## Upgrade without losing settings

1. Unzip this into a fresh folder; open PocketGPT/PocketGPT.ino.
2. Keep existing ESP32 core 2.0.17 and the exact external libraries specified in START_HERE.md. No additional external library is needed. You do not need to download or reinstall already-installed versions. Keep **ESP32 Dev Module** (the board you successfully flashed), 4 MB flash, default partition scheme, no PSRAM and upload speed 115200.
3. Set **Erase All Flash Before Sketch Upload = Disabled**; keep the same partition scheme. Upload. The NVS namespace, record layout and version are unchanged from v2.1. Saved credentials should survive normal flashing; do not use erase-all. Never publish your API key.
4. Open Serial Monitor at 115200. If the boot message was missed, power-cycle. Confirm PocketGPT v2.2 in the serial log.

## First tests, in this order

When idle, send each command by typing the specified single letter into the Serial Monitor input and clicking Send (any line-ending option is fine). Wait for each test to finish. Keep the device near you and don't start a voice turn until it is idle.

- **h**: report RAM, largest free block, Wi-Fi signal/status, actual flash and PSRAM.
- **t**: play a short soft tone locally, with no API. An I2S success message confirms samples were delivered to the driver; your ears must verify speaker output.
- **m**: capture microphone for two seconds and report sample count, peak and mean absolute amplitude. Speak near the mic. No data is saved or uploaded.
- **c**: establish an authenticated TLS WebSocket, wait for session.created and session.updated, then close without submitting a question or requesting generation. This can isolate connection/session issues, but does not conclusively test generation credits or audio.
- After the tests, hold the button for 2-3 seconds, say "Can you introduce yourself?" and release. One turn is submitted at a time; a failed turn is not automatically re-submitted, avoiding accidental duplicate API charges.

## What the stages mean

| Last stage / error | Interpretation |
|---|---|
| NTP | Time sync needed before certificate checking |
| DNS | DNS or internet reachability |
| WSS_CONNECT | TLS, API authentication or WebSocket upgrade (generic transport error may not reveal exact cause) |
| SESSION_CREATED | Waiting for initial server event |
| SESSION_UPDATE | Session configuration or acknowledgement |
| AUDIO_CLEAR | Server did not acknowledge clearing old input |
| AUDIO_UPLOAD | File read, base64, send or connection failure |
| AUDIO_COMMIT | Server did not acknowledge end of recording |
| RESPONSE | Model response, API error code, decoding, or storage |
| PLAYBACK | Speaker I2S or file playback issue |

A 15-30 second amber-light interval by itself could not distinguish among connection, session or commit timeouts in v2.1. This release prints elapsed time, disconnect notifications and free RAM at the stages. No authorization header, API key, full server payload or transcript is printed. The existing setup-hotspot password is intentionally printed when opening the physical setup portal; redact it if sharing logs. The connection and acknowledgement timeouts have increased modestly, and handshake reconnection may be attempted before a session is created, but no paid response is retried automatically. TLS certificate verification remains enabled.

## Validation and outstanding limitations

The device uses flash buffering due to its limited RAM. Audio decoding now uses a 768-byte scratch buffer instead of 12,288 bytes (11,520 fewer static bytes, before the other changes); actual peak TLS/WebSocket heap must still be measured. The 12-second question and 18-second played reply limits remain. Output is decoded after receipt of the JSON WebSocket event; oversized frames can still exceed device/library limits. Wi-Fi connectivity and API authentication are not substitutes for confirming physical microphone and speaker function.

Existing credential tests and source/schema checks can be run without touching credentials. No Arduino toolchain or hardware is available in this preparation environment, so **v2.2 has not been compiled, flashed or tested against the live API**. Version 2.1 was compiled and uploaded successfully on the user's device. The purpose of this build is to identify the new failure and validate the audio path. No live paid request was made in preparation. Credentials remain in unencrypted ESP32 NVS; use a dedicated restricted project key and configure the portal privately.

If compilation succeeds, send the serial log from the h/t/m/c tests and one short push-to-talk turn, with any secrets removed. If compilation fails, send the complete compiler output.
