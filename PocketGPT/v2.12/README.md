# PocketGPT v2.12 for the original M5Stack ATOM Echo

Open PocketGPT/PocketGPT.ino. Keep the working board, core and partition. Disable full flash erase. Read LATENCY_TEST.md to compare the two playback modes. No additional libraries, gateway or external memory are required. This is a source release for testing.

## Microphone mute

1. Open http://pocketgpt.local/ or your device IP on your local network. Log in with your existing dashboard password. Refresh any tab left open from the previous version.
2. Choose **Mute mic** at the top. Wait for **Mic muted** and the **solid red LED**. The optional SH1106 shows MIC MUTED when idle. Dashboard requests are handled between operations. An ongoing recording can finish and be sent before mute takes effect. Treat Pending or Status unknown as unconfirmed.
3. Try the wake phrase, front button, and serial m command. None should start recording. The speaker test still works. Amber indicates setup or processing when unmuted. Flashing red indicates an error when unmuted. Solid red takes priority while muted.
4. Power-cycle and verify that mute returns. Choose **Unmute mic**, release any held button and wait for green. Saved wake settings and voice samples are retained. Muting cancels local wake tests and unfinished enrollment.

This is a software mute. It stops microphone capture in firmware and blocks the I2S receiver. It does not disconnect microphone power. The first upgrade defaults to the previous enabled behavior. A dedicated micMute value in the pocketgpt NVS namespace stores subsequent choices. A temporary mute warning means persistence failed. Verify the LED after power cycling. Older firmware ignores this flag and a full erase removes it.

## Playback retained from v2.11

Version 2.10 wrote incoming replies to LittleFS while the speaker read other files. That overlap could contribute to gaps. The new default keeps the reply queue in RAM. The microphone recording still uses LittleFS before generation. A separate FreeRTOS task supplies I2S and publishes waveform samples for the main loop. The microphone, Wi-Fi settings, wake templates, dashboard, selected voice and volume settings are retained.

Local IMA ADPCM compresses each 16-bit sample to four bits and decodes at 24 kHz. It can slightly change voice quality. No network codec or API change is needed. The queue reuses 10 KiB of upload scratch after commit and adds up to 30 KiB in 2 KiB pages. Capacity ranges from 0.8 to 3.2 seconds. Playback starts after 0.64 to 1.6 seconds of audio or when a shorter reply completes. Refill waits for up to 1.2 seconds of audio. All times refer to audio duration. Network delays can still cause interruptions.

If the streaming path cannot keep 100 KiB of total free heap and a 60 KiB contiguous block after setup, the firmware falls back to saving the entire PCM reply before speaking. It also falls back on speaker setup or task creation failure. It does not retry generation automatically. To compare modes send b while idle at 115200 baud. To force full buffering across reboots set ENABLE_STREAMING_PLAYBACK to 0 in config.h and rebuild.

## v2.9: preconnect before speaking (retained)

On a normal boot, with Wi-Fi configured and connected and voice storage available, PocketGPT now starts clock synchronization before mounting the filesystem and prepares an authenticated Realtime session once before the green ready LED. The OLED/LED show CONNECTING API/amber during setup. This moves the DNS/TLS/WebSocket/session setup out of the first voice turn while the connection remains valid. It does not send audio or request a response. A failure returns to normal idle service; later voice requests connect on demand. It does not repeatedly reconnect in the background or automatically preconnect after a panic, watchdog or brownout reset. You can manually warm a session with serial command **w** while idle. The old **c** command still tests and closes its connection. Setup, enrollment and local wake tests remain local.

The wake phrase, microphone and OLED signal processing from working v2.8.1 are unchanged. Use ESP32 board package **2.0.17**: the user confirmed zero-sample microphone capture on 3.3.12 was resolved by returning to 2.0.17. Do not change board package or partition. Existing low-latency audio playback remains enabled. The boot banner logs the actual core version and numeric reset reason. See LATENCY_TEST.md for A/B comparison.

## v2.8.1 compilation hotfix (retained)

The reported missing `mbedtls_sha1_ret` symbol is addressed in direct_ws.h by checking MBEDTLS_VERSION_NUMBER: 2.x calls mbedtls_sha1_ret, 3.x calls mbedtls_sha1. This maintains the RFC6455 WebSocket accept-hash verification; certificate validation is unchanged. The recommended board package remains Espressif ESP32 **2.0.17**, since full ESP32 Arduino 3.x I2S, networking and filesystem compatibility has not been verified. Check the actual Boards Manager version and the verbose compiler platform path. Adafruit NeoPixel and ArduinoJson duplicate-library notices are separate from this SHA-1 compilation error.

## Start here if enrollment works but the wake phrase is not detected

See **WAKE_TROUBLESHOOTING.md**. v2.7 retains v2.6's saved templates (same NVS key and model layout), but fixes how the streaming microphone frames are assembled, calibrates room noise before detecting speech, improves segmentation and tolerance at phrase boundaries, and adds a local-only diagnostic test with measured scores. Existing voice templates can be tested before retraining. Keep **Erase All Flash Before Sketch Upload disabled**.

## Offline wake phrase and audio waveform display

**Read WAKE_WORD_AND_OLED.md first** for the wiring instructions, enrollment process, and important testing limitations. The optional 128x64 I2C SH1106 uses GPIO26 (SDA), GPIO32 (SCL), ground and 3.3 V power. The OLED waveform responds to the actual PCM speaker samples. The speaker-dependent wake template must be enrolled by you before enabling; wake detection is disabled until enrollment and explicit activation. This is an experimental pattern matcher, not a professionally trained universal wake model. No new external libraries or runtime PC. The same LAN dashboard password and regular settings from v2.5 are retained.

## Fix the reported model_not_found error

The log showed certificate-validated TLS, HTTP 101 and a verified WebSocket accept hash, followed by an OpenAI `model_not_found` error before `session.created`. That is a server model/access rejection, not an I2S, upload, Wi-Fi or certificate problem.

1. Open https://platform.openai.com/settings/organization/projects in your OpenAI account. Find the project that owns the API key configured in PocketGPT. Under **Limits > Model usage**, confirm the desired Realtime model is allowed (requires appropriate administrative permissions).
2. With v2.12, choose a Realtime AI model in the private setup page or the regular LAN dashboard. The original `gpt-realtime-2.1-mini` is retained by default; it is a published model, but this project's access is not established.
3. If the original model is not available, try **gpt-realtime-1.5** if the project allows it. Save the settings and choose **Test OpenAI connection**. Alternatively the legacy **gpt-realtime-mini** is a temporary option if available; it is deprecated and scheduled to shut down January 20, 2027. Another current option is **gpt-realtime-2.1**. Model prices vary; no automatic fallback or paid retry is performed.
4. A PASS means session setup succeeded with that model and voice. It doesn't guarantee generation credits. Make one brief push-to-talk request after the green LED returns. If all models return model_not_found, check the project, key permissions and model access; changing firmware cannot grant those permissions.
5. If changing an API key, generate a dedicated replacement at https://platform.openai.com/api-keys and enter it through the private hotspot. Never send your secret key in chat. Revoke any exposed key.

References: https://developers.openai.com/api/docs/models/gpt-realtime-2.1-mini ; https://developers.openai.com/api/docs/models/gpt-realtime-1.5 ; https://developers.openai.com/api/docs/models/gpt-realtime-2.1 ; https://developers.openai.com/api/docs/deprecations ; https://help.openai.com/en/articles/9186755-managing-projects-in-the-api-platform ; https://developers.openai.com/api/docs/pricing

## Upgrade from an earlier release

1. Extract the entire project. Open `PocketGPT/PocketGPT.ino` in Arduino IDE.
2. Keep the board and settings that worked for your device. Original ATOM Echo ESP32-PICO-D4, **ESP32 core 2.0.17**, 4 MB flash, default partition scheme, PSRAM disabled, upload speed 115200. ESP32 Dev Module or the already working ATOM/PICO-D4 definition. Do not change your partition scheme; the detailed preset requires at least 1,217,536 bytes of LittleFS, and your prior device log reported 1,441,792 bytes.
3. Keep WebSockets 2.6.1, ArduinoJson 6.21.5, Adafruit NeoPixel 1.12.5. All other dependencies (including WebServer and ESPmDNS) are built into the ESP32 board core. No new external libraries.
4. Set **Erase All Flash Before Sketch Upload = Disabled**. Verify and upload. NVS migration preserves stored credentials and v2.4 preferences. A v2.3 or older credential-only record receives defaults including 75% volume. Earlier records remain for rollback; voice preference edits update profile3.
5. Open Serial Monitor at 115200. Check for the startup banner and `[LAN] Dashboard: http://...` when connected. The device should show green when ready or solid red when muted.

## Connect through the normal Wi-Fi network

First obtain the unique dashboard password (one-time setup):

1. Unplug power. Hold the front button while reconnecting power; keep held for three seconds after boot and release. The LED stays red if muted.
2. Connect your phone to **PocketGPT-Setup-XXXX**, with its existing setup hotspot password (printed in Serial Monitor in setup mode if forgotten). Stay connected even if the phone reports no internet.
3. Open **http://192.168.4.1/** in a regular browser. Under **Normal Wi-Fi dashboard**, note the unique dashboard password. It is not the hotspot password or your OpenAI API key.
4. Save & Restart, retaining already saved Wi-Fi and API key by leaving their secret fields blank. Join your regular 2.4 GHz Wi-Fi network again.
5. From any normal browser on the same local subnet, visit the assigned IP shown in your router's client list or boot log (for example `http://192.168.1.42/`), or **http://pocketgpt.local/** if the browser/OS supports mDNS. Sign in as **admin** using the private dashboard password. Use HTTP on your private LAN, not HTTPS. If the router changes the IP, use the newly assigned address. Optionally reserve the IP on the router. mDNS can fail on networks with multicast blocked; direct IP is the fallback.

The browser dashboard runs on the device itself when connected in station mode. No website or external server needs to remain active. It is intentionally served from the single Arduino main loop to avoid simultaneous mic/speaker/API activity; controls and status polling pause during listening, API processing, playback or tests. Wait for the green LED and reload if necessary. Client isolation on guest networks can prevent access.

## Dashboard controls

| Setting | Default | Options |
|---|---|---|
| Assistant name | PocketGPT | Up to 32 UTF-8 bytes; no control characters or surrounding spaces |
| Speaker volume | **75%** | 0–100%, lower if distorted; 0 mutes |
| Microphone sensitivity | 2x | 1–4x; lower if clipped |
| Voice | marin | alloy, ash, ballad, coral, echo, sage, shimmer, verse, marin, cedar |
| Realtime AI model | gpt-realtime-2.1-mini | Explicit selected model, current choices include 1.5 and 2.1; legacy mini deprecated |
| Response length | Balanced | Short (~18 words / up to 12 s), Balanced (~35 words / up to 18 s), Detailed (~50 words / up to 24 s) |

The wake-word settings and enrollment actions appear in the separate Hey PocketGPT section. Existing saved preferences are preserved, including a previously changed volume. The words/duration caps are guidance and playback caps, not a guarantee of exact output duration. Save settings persists the profile, closes the old OpenAI session and applies the new settings on the next request, without a device restart.

Wait for green after startup preconnect (amber means connecting). The browser dashboard is temporarily unresponsive during the synchronous connection attempt. Live status displays assigned IP, RSSI, free heap, uptime, voice readiness, selected model and most recent dashboard action/test result. It refreshes every 10 seconds while the device responds. Speaker test produces a short, faded 600 Hz tone at the unsaved slider setting; no API request or profile write. Test OpenAI connection uses saved model, key and voice to open a Realtime session without sending recorded audio or requesting generation. The result appears in the status panel after the operation completes; timeouts may take over a minute. Restart reboots the device without erasing the profile.

## Change Wi-Fi or API credentials

The private setup mode is the only web interface allowed to change Wi-Fi credentials or the OpenAI key. Hold the button for three seconds at power-on, release it, connect to the WPA2 setup hotspot and browse http://192.168.4.1/. Enter a new key and/or Wi-Fi settings, and choose Save & Restart. Leave Wi-Fi password blank to keep it only when the SSID is unchanged; check open network only for an intentionally passwordless connection. A blank API key retains a saved key. The dashboard password is shown here only.

**Save & Test API** saves and temporarily closes the AP, DNS and web server; it connects to the selected Wi-Fi and performs the same Realtime session check. It restores the private hotspot, which may require your phone to reconnect. After the check, return to the setup page to read PASS/FAIL, then select Save & Restart. The hotspot has a ten-minute window (refreshed after an API test). Saved secrets are not rendered.

## First installation

Use START_HERE.md for exact pinned archive setup if the libraries aren't installed. Upload once; capture the setup hotspot name/password on Serial Monitor. Configure the device via the setup page. A reasonably stable 2.4 GHz internet-enabled network is required; the API service needs network access but no local PC or phone.

## Normal operation

USB or power-bank power. Solid red = mic muted, green = ready, blue = record (hold button up to 12 seconds), amber = processing or setup, purple = playback, flashing red = failure. Release to submit. Setup can also open after Wi-Fi connection failure. Use the dashboard when idle.

## Security and persistence

The normal dashboard runs only in connected STA mode; it validates the exact IP or pocketgpt.local Host header and local subnet, requires HTTP Digest authentication with a separate random 24-hex-character password, checks a random CSRF token for POST operations, and rejects credential-update fields. Restart, settings and tests are POST-only. Dashboard stops before entering setup and on disconnect/IP change. These are prototype defenses, not a security audit: HTTP is **not encrypted**, and Digest is not an HTTPS replacement; network-level attackers may observe or interfere with traffic. Only use on a trusted private LAN; do not forward port 80 or expose it publicly. Wi-Fi/API credential changes remain in the isolated WPA2 private setup hotspot. The dashboard password is recoverable in that hotspot, not printed at normal boot. No key is bundled.

The atomic versioned profile3 stores credentials and preferences. Legacy profile2/settings are left for rollback; a corrupt new profile prompts setup rather than silently reverting. Flash/NVS is not encrypted and physical extraction is possible. Temporary PCM audio files are removed after each operation, not securely erased. TLS certificate validation with OpenAI is retained. An embedded long-lived API key is a private-prototype tradeoff; production deployments should use a secure backend. API billing is separate from a ChatGPT subscription.

## Verification

Host C++ tests exercise the actual portal/dashboard handlers with mocks: v2.3/v2.4 migration, default 75%, validation, persistence, model selection, authentication route checks (simulated Digest), subnet/Host/CSRF rejection, secret isolation, queued actions, disconnect/IP changes, AP/STA separation; credential and wire-format tests pass. Synthetic wake segmentation/matching and mock OLED waveform/I2C tests also passed. No ESP32 toolchain, hardware or actual API access was available here; actual wake-phrase accuracy remains unverified. Full embedded compilation, real Digest authentication/mDNS, flash footprint and actual model access are **not confirmed**. Preserve your existing working firmware and settings. Use DIAGNOSTICS.md if you encounter failure.
