# PocketGPT v2.7 — Hey PocketGPT + OLED

## What is included

- Original M5Stack ATOM Echo (ATOM Voice) standalone voice assistant.
- The password-protected LAN configuration at `http://pocketgpt.local/` or the assigned IP.
- Optional SH1106 128x64 I2C OLED with a live amplitude waveform based on the **actual post-volume PCM written to the speaker**. Listening uses the captured microphone PCM. Status also shows connecting, setup, ready, enrollment, thinking and errors.
- Experimental, offline, **speaker-dependent** wake-word matching for the phrase **Hey PocketGPT**. You supply three examples by button recording. This is a custom lightweight spectral-feature/DTW enrollment system, not Espressif's trained WakeNet model or a general-purpose keyword recognizer.
- Existing push-to-talk, model/voice settings, speaker tests, API tests and private Wi-Fi/API configuration are unchanged.

## 1. Connect the display

Assumed display: a four-pin **SH1106 controller, 128×64 monochrome, I2C** OLED; not a SPI display, not an SSD1306 driver, and not necessarily the earlier 0.96-inch transparent OLED module. Use a 3.3 V-compatible module.

| OLED signal | ATOM Echo connection |
|---|---|
| VCC / VDD | **3V3** exposed pin |
| GND | GND (Grove black or exposed GND) |
| SDA | GPIO26 (Grove yellow) |
| SCL / SCK | GPIO32 (Grove white) |

```
Original ATOM Echo               SH1106 I2C OLED
-------------------              ----------------
3V3 exposed pin ---------------- VCC
GND ---------------------------- GND
GPIO26 (yellow) ---------------- SDA
GPIO32 (white) ----------------- SCL

Grove red = 5V: leave disconnected for a 3.3V OLED.
```

**Power off before wiring.** Use a common ground and 3.3 V I2C pull-ups. Many OLED breakout boards pull SDA/SCL up to VCC; never expose the ESP32 signal pins to 5 V. Verify your module's voltage, controller, and actual printed pin labels. Do not assume every module uses the same pin order. The Grove red conductor is 5 V; it is not 3.3 V. Use the ATOM's exposed 3V3 pad for a compatible OLED, or a suitable regulated 3.3 V supply with common ground if needed. Do not connect competing supplies together. Use the short cable, keep GPIO19,22,23,33 free for the original mic and speaker, and use only the correct display pins.

The firmware probes I2C addresses **0x3C and 0x3D** at boot, using GPIO26 as SDA and GPIO32 as SCL and a built-in lightweight SH1106 driver (128-column display mapped into 132-column controller RAM at offset 2). The OLED is optional: if absent, or an I2C transfer fails, normal audio operation continues; reconnect only with power off, then reboot to detect it again. The actual module's 128×64 orientation/offset is not hardware-qualified.

Hardware reference: https://docs.m5stack.com/en/atom/Atom_Voice (see the Grove and audio pin map). SH1106 controller reference: https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/kinetis/46518/1/SH1106%20datasheet.pdf

## 2. Upload

Keep ESP32 Arduino core **2.0.17**, existing board definition for ESP32-PICO-D4 / original ATOM Echo, 4MB flash, default partition, no PSRAM, 115200 upload speed. Set Erase All Flash Before Sketch Upload to Disabled. Use the three pinned external libraries from v2.5 (no new external OLED, DSP or speech library). The OLED driver uses the core Wire library. Verify first; the firmware cannot be fully compiled or flashed in the preparation environment. If the sketch or RAM does not fit, do not reduce the required LittleFS audio partition blindly; share the full compile size and log. The current version preserves the v2.5 profile and dashboard password; wake enrollment uses a separate NVS key.

## 3. Enroll your own wake phrase

The starting activation mode is push-to-talk only. This prevents unsolicited API usage until you have trained and explicitly enabled wake detection.

1. Open the regular Wi-Fi dashboard in a browser (the assigned IP is now also shown at the bottom of the idle OLED).
2. Sign in as **admin** with the existing unique dashboard password. If forgotten, hold the front button at power-on for setup, connect to the private hotspot and retrieve it from http://192.168.4.1/.
3. Under **Hey PocketGPT**, click **Enroll / retrain wake phrase**. The display shows "ENROLL WAKE WORD" and "HOLD BUTTON 1/3".
4. In a quiet room, hold the physical front button and say **"Hey PocketGPT"** naturally, in one continuous phrase. Hold quietly until the blue LED (the microphone first calibrates room noise, approximately half a second). Say the phrase, keep holding for a short pause, then release. Do not include the actual question. Speak consistently, near the microphone. The phrase must be roughly 0.55–2.5 seconds long; avoid a pause longer than about 0.48 seconds between words. 
5. Repeat for samples 2 and 3. The live device status reports progress. If samples differ too much, are too short/long, or enrollment expires after two minutes, retrain. Prior saved examples are retained after rejected/cancelled retraining.
6. Once the dashboard reports three enrolled samples, reload the page. Choose **Push-to-talk only**, set **Sensitive** for the first diagnostic attempt, and click **Save wake settings**. Then run **60-second local wake test**. After a successful match, choose **Wake phrase + push-to-talk**, select the lowest sensitivity that still works, and save. The display changes to "HEY POCKETGPT".

Say the phrase in the same voice, cadence and pronunciation used to enroll. Wait for the short acknowledgement tone and the "ASK YOUR QUESTION" display, then ask your question. There is a five-second wait for speech. Recording ends after about 1.5 seconds of detected silence, when the 12-second total record limit is reached, or if the physical button is tapped to cancel. Very short or silent automatic recordings are discarded without an API request. The wake phrase itself is not sent to OpenAI. The OLED shows "THINKING" and then "SPEAKING" with an audio-reactive 32-bar waveform when voice PCM is written to the speaker. When finished, the device returns to wake listening, with a short re-arm delay and no detection during playback. At 0% speaker volume the chime is muted; use the screen/LED.

If the phrase is frequently missed, see WAKE_TROUBLESHOOTING.md for the live matcher diagnostics and try Sensitive or retrain. If false activations occur, use Strict, retrain in a quiet room, or disable hands-free mode. Push-to-talk is always available outside enrollment, recording and processing. The dashboard can disable hands-free detection and delete enrolled voice features. Previously saved data is not securely erased from physical flash.

## 4. Limitations and validation

The custom detector is a speaker-dependent experimental approximation, using a bounded 256-point spectral transform, 12 frequency-shape coefficients, three enrolled examples, silence-based segmentation and dynamic time warping. It does **not** validate that the three enrollment samples literally contain the words "Hey PocketGPT"; it matches their acoustic patterns. It is not speaker verification, does not guarantee that other voices cannot trigger it, is not an always-on universal neural model, and cannot promise reliable detection across distances, background noise or different speakers. Unlike a commercially trained wake-word engine, incorrect activation is possible. A false wake can lead to API use if follow-up speech is detected. Enable only if this tradeoff is acceptable; turn off hands-free mode when not in use. No idle audio is streamed to a cloud service. Only feature vectors are stored in NVS; they are not encrypted, and enrollment may contain sensitive voice-derived data. The question still uses the existing authenticated OpenAI API.

Core memory and flash must fit on the original ATOM Echo. The project uses no PSRAM but adds limited static buffers for the feature extractor, templates and OLED frame. Listening and speaking remain sequential because the mic/speaker share the I2S clock; interruption during playback isn't supported. Network and display work can cause occasional detection gaps; the OLED is updated incrementally to minimize bus delays. If OLED silence or waveform playback stutters, disconnect it (power off first), test again, and send diagnostics.

**Tested in the preparation environment:** actual template matcher and segmenter with synthetic audio, model checksum, mocked OLED address and command handling, PCM amplitude/mute transitions, failure fallback, mocked dashboard wake enrollment and enable/disable/delete/persistence, previous security, portal and wire-format tests. **Not tested:** Arduino ESP32 target compile/link, actual physical SH1106, clock/I2C scheduling, exact model access, or wake-word accuracy on real microphone speech. Host tests do not establish real-world recognition accuracy. Keep v2.5 as your rollback copy.

## 5. Quick visual troubleshooting

- No OLED: verify printed SDA/SCL labels, 3.3 V power, common ground, module is SH1106 I2C; Serial says `[OLED] No display found` if not detected.
- OLED shows only idle status: wake word disabled unless enrolled; try push-to-talk first.
- Recognized but no question: wait for the tone/ASK YOUR QUESTION, then speak within 5 seconds. Test with a brief clear question.
- Wake word consistently fails: speak naturally without a long internal pause, retrain at the same distance, verify the microphone is working. Report the serial log with credentials removed.
- OpenAI errors: see README.md for model selection and project access.
