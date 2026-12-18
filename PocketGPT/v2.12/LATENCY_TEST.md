# Compare playback on the ATOM Echo

1. Keep the working board profile, ESP32 core 2.0.17, partition and libraries. Disable Erase All Flash Before Sketch Upload. Verify and upload PocketGPT/PocketGPT.ino from this folder.
2. Open Serial Monitor at 115200 baud. Check the v2.12 banner. Send `h` for detected flash and PSRAM in bytes. Zero PSRAM means none is available to this firmware. Leave Octal PSRAM disabled on the ESP32-PICO-D4. Use `t` to check the local tone.
3. Wait for green. Ask for a slow count from one to twelve with the button. Listen to the start, middle and end. Record the [AUDIO], [RAM], [LATENCY] and [API] Received lines. Avoid sharing passwords, keys or setup output.
4. While idle send `b` once. Look for Full PCM buffering selected. Repeat the question at the same volume. The second turn waits for the entire reply and uses uncompressed PCM. Both turns use the API and can incur charges. The two responses can vary.
5. Send `b` again or reboot to return to the default. Set ENABLE_STREAMING_PLAYBACK to 0 in config.h and upload for always-buffered operation. The serial toggle does not write to flash or override a compile-time disable.

## Reading the logs

- [AUDIO] RAM ADPCM shows actual queue capacity and startup target in milliseconds of speech. Playback starts at the target or on completion of a shorter reply. A full queue slows the receiver until a slot is free.
- [AUDIO] Full PCM buffering means streaming was disabled, manually bypassed or could not reserve enough resources. No [RAM] summary is expected then.
- rebuffer counts times the speaker found no complete queued frame after starting, before input was marked done. The last wait can be for response.done. A nonzero count suggests starvation. It does not measure audible gaps directly.
- max_delta_gap_ms measures from finishing one audio event to processing the next. It includes local processing and network time. max_write_gap_ms measures the largest interval between successful I2S write completions, including refills. Each full block represents 20 ms of sound. Sustained delays beyond the roughly 64 ms DMA capacity warrant attention even with rebuffer=0.
- peak_ms is the maximum queue depth in 20 ms units, rounded up for the final partial block. played counts equivalent mono PCM bytes. Equal byte counts establish length only. stack_watermark is the smallest sampled free worker stack value.
- Compare first PCM and first speaker data to assess the startup tradeoff. Local response.done timing includes backpressure. If both modes stutter, check the local tone and compare at lower volume with a stable power source. If only RAM mode stutters, use full buffering while diagnosing the log.
