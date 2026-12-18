# PocketGPT v2.11 verification

Nine C++ tests and both Python harnesses passed. The worker also passed address and undefined-behavior sanitizer checks with leak detection disabled because the host cannot run LeakSanitizer. Host tests use synthetic data, mocked peripherals and accelerated timing. No ESP32 binary was built. No actual API request, hardware flash or listening test was performed.

- The RAM player test exercises startup, forced starvation, refill, a one-sample reply, an odd final sample count, repeated ring wraps, cancellation and I2S failure. A nearly 24-second stereo output stream is compared sample by sample with a continuous local ADPCM reference.
- The sketch harness extracts the actual playback and turn functions and runs the player with mocked I2S, filesystem, task and transport interfaces. It checks 345,600 PCM bytes without reply-file writes, manual buffering, low heap, worker creation failure, transport failure, I2S error and a short reply. Heap readings are simulated. Actual allocation and scheduling can differ.
- The codec test checks a small known vector, predictor tracking at extremes and a synthetic two-tone signal. The codec is lossy. The synthetic signal cannot establish perceptual quality.
- Further tests cover credential validation, setup, dashboard, OLED, wake processing, WebSocket framing, preconnect and both SHA-1 function signatures.

Use g++, Python 3 and OpenSSL development headers for these optional host checks.

```sh
set -e
for src in tests/*_test.cpp; do
  g++ -std=c++17 -O2 -pthread -Itests/mocks "$src" -o /tmp/pocketgpt-test
  /tmp/pocketgpt-test
done
python3 tests/sha1_compat_test.py
python3 tests/stream_integration_test.py
```
