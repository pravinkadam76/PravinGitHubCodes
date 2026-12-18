# PocketGPT v2.7 — Wake word reliability and diagnostics

## Why enrollment can pass but live activation fail

The original v2.6 checked similarity between its three button-recorded samples. That alone did not establish whether a later hands-free recording would be recognized. v2.7 specifically addresses these possible failure points:

- The original fixed initial microphone-noise estimate could incorrectly classify a noisy room as continuous speech, then remain stuck in an overlong segment. v2.7 measures ambient sound for about 450 ms at startup, tracks the noise floor, uses separate start/end thresholds, and recalibrates after overlong sound.
- v2.6 rejected entire microphone blocks when an I2S read returned fewer bytes than requested. v2.7 assembles partial reads into a complete 512-sample block, checks timeouts and retries the microphone after repeated read failures.
- The original roughly 320 ms pause was short for some pronunciations of "Hey PocketGPT". v2.7 allows approximately 480 ms of quiet and fixes the trailing-silence overflow at the maximum phrase length.
- Template matching now tolerates a few frames of timing mismatch at either edge, and the Strict, Balanced and Sensitive settings use revised calibrated thresholds. The median of three template distances still requires at least two to agree.
- Enrollment now has a clear amber/blue LED sequence, allowing the detector to measure room noise before capturing the phrase. The v2.6 host test is also corrected for the Arduino `PI` macro conflict.

These are source-level changes addressing likely causes, not a confirmed diagnosis of the specific device until real logs are available.

## Upgrade without losing configuration

Extract the complete ZIP, and open `PocketGPT/PocketGPT.ino` in Arduino IDE. Use the same board target, original ESP32-PICO-D4, ESP32 Arduino core 2.0.17, default partition and pinned external libraries as before. **Turn off Erase All Flash Before Sketch Upload.** No change to OLED wiring, Wi-Fi credentials, API key, dashboard password or audio/model choices. The original three saved templates and activation setting are retained because the feature format, NVS key and stored model layout were not changed. You can test those templates first. After upload, the serial banner and dashboard should both indicate v2.11 (the wake engine is unchanged from v2.7).

## Run a free local-only wake detector check

1. Open http://pocketgpt.local/ or the assigned IP shown on the display. Sign in as `admin` with your existing unique dashboard password.
2. Verify **Hey PocketGPT** says three samples are enrolled. If not, enroll as described below.
3. Select **Push-to-talk only** and **Sensitive** from the wake settings. Click **Save wake settings**. This ensures that automatic wake-triggered API requests remain disabled even after the test expires.
4. Click **60-second local wake test**. This temporarily starts offline listening regardless of the saved activation mode. The screen displays LOCAL WAKE TEST; allow at least one second for ambient calibration.
5. Speak **"Hey PocketGPT"** continuously, from the same distance used when enrolling (try about 20–30 cm). Pause about one second. A match plays a short local tone and shows TEST MATCH on the OLED. A muted speaker may not emit the tone; check the display and status.
6. Wait for the dashboard status to refresh (every ten seconds). Look at the candidate count, last score and threshold. Repeat the phrase a few times in the 60-second window. The test intentionally does not create an OpenAI request upon a wake-word match. Manual push-to-talk is still functional and can make requests; do not press it during the local test.
7. When you can reliably get matches, end the test (or let it expire). Choose **Wake phrase + push-to-talk** and save. Start with Sensitive, then try Balanced or Strict if it wakes accidentally. Wait at least one second after saving. Say the wake phrase, pause for the acknowledgement tone, then ask the question.

The local test is temporary, not persisted in NVS. It lasts 60 seconds, or until End local wake test or a settings change. Your saved activation mode resumes afterward. A match in progress during the test stays local even if the window expires before the matching operation completes.

## How to read the new diagnostics

Open the dashboard and watch the **Device status** block; it updates automatically while the device is idle. Serial Monitor at 115200 gives additional logs.

| Observation | Meaning / next step |
|---|---|
| Detector says paused, no test, and mode is push-to-talk only | Normal: automatic microphone capture is off. Start local wake test or enable wake mode. |
| Microphone frames stays at zero during a test | Mic is not delivering complete blocks. Look at read errors; test push-to-talk and serial `m`. |
| Frames increase but peak barely changes | Microphone signal is very weak or silent. Move closer, speak clearly and verify push-to-talk recording. |
| Frames increase, no candidates, short/long counters increase | Speech segmentation is not capturing a complete phrase. Wait for calibration, speak without long gaps, then pause. Retrain in quiet surroundings. |
| Candidates increase, score is above threshold | Detector heard a phrase but acoustic matching rejected it. Try Sensitive, then retrain with a consistent natural phrase. |
| Matches increase, local tone/display confirms | Wake detector is working. If normal voice operation fails, look for acknowledgement/recording or API-stage issues rather than training again. |
| Read errors/gaps grow rapidly | I2S or blocking/CPU timing issue; capture serial output and check if it improves with the browser page closed. |

Examples (illustrative only, not measurements from your device):

```
[WAKE MIC] blocks=180 level=92 peak=2270 noise=88 gate=226 candidates=1 readErrors=0 gaps=0
[WAKE] Candidate 38 frames, scores 11.0/13.0/15.0, median 13.0, limit 16.0 => MATCH
```

Scores are distances, not percentages or confidence values: lower is better. The threshold is calculated from enrollment consistency and sensitivity. Increasing sensitivity may make unwanted activation more likely.

## Retrain if needed

1. Under Hey PocketGPT, select Enroll / retrain wake phrase.
2. Hold the ATOM's button and remain quiet while the LED is amber (approximately 0.45–0.7 seconds). Wait for the blue LED / SAY HEY POCKETGPT on the OLED.
3. Say **Hey PocketGPT** naturally in one continuous phrase. Do not add a question or extra words. Hold the button for another half-second, then release.
4. Repeat three times. Wait until the dashboard confirms all three saved. After successful retraining, automatic wake mode is intentionally disabled until explicitly enabled; run the local test first.
5. If enrollment cannot accept a phrase, try speaking slightly closer or a little faster; avoid a long pause between "Hey" and "PocketGPT". The detected voiced phrase must be about 0.55–2.50 seconds.

## Limits

The original ATOM Echo has limited RAM and flash. This implementation remains an experimental, speaker-dependent spectral template matcher, not a purpose-trained wake-word neural network or general speech recognizer. No actual microphone waveform or live recognition test on your hardware was available at preparation. A false activation can still cause API usage in normal mode if the detector captures subsequent speech. Use Strict or disable automatic mode if unwanted. The diagnostic test and improved sensitivity do not establish guaranteed real-world wake recognition; the new logs give us the information to tune the next revision. No new runtime PC or additional libraries required. Host tests validate synthetic patterns and mocked actions only; target Arduino compilation and hardware validation remain outstanding.
