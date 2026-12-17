# PocketGPT v2.7 — Host test results

All six host executables ran successfully:

Sensitivity 0: close=2.40278 unrelated=48.1736 threshold=9
Sensitivity 1: close=2.40278 unrelated=48.1736 threshold=12
Sensitivity 2: close=2.40278 unrelated=48.1736 threshold=15
Wake FFT features, DTW accept/reject, corrupt model, adaptive noise, silence-tail boundary, short/overlong recovery passed (synthetic audio only).
LAN dashboard mocked routing: authentication, subnet/Host, CSRF, credential isolation, validation, persistence, queued API test/restart, local-only wake-test routes and diagnostics, disconnect/IP change/AP isolation passed.
Profile migration, settings, form bounds, secret non-disclosure, CSRF, speaker route, isolated API-test transition, and corruption tests passed.
SH1106 I2C address fallback, column offset, PCM-reactive envelope, mute and disconnected-display fallback passed (mock Wire).
All credential validation assertions passed
RFC6455 header, length and masking checks passed.

Synthetic patterns and SDK/peripheral mocks only; actual ESP32 compilation, user speech, and physical display/I2S timing remain unverified.
