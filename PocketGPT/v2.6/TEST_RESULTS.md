# PocketGPT v2.6 - Host test results

All six C++ host test executables ran successfully:

Wake FFT features, DTW accept/reject, corrupt model, silence segmentation, short/overlong rejection passed (synthetic audio only).
SH1106 I2C address fallback, column offset, PCM-reactive envelope, mute and disconnected-display fallback passed (mock Wire).
LAN dashboard mocked routing: authentication, subnet/Host, CSRF, credential isolation, validation, persistence, queued API test/restart, disconnect/IP change/AP isolation passed.
Profile migration, settings, form bounds, secret non-disclosure, CSRF, speaker route, isolated API-test transition, and corruption tests passed.
All credential validation assertions passed
RFC6455 header, length and masking checks passed.

These are synthetic audio and mocked SDK/peripheral tests. No target Arduino compilation, hardware flashing, real wake-word accuracy, or live OpenAI request was performed.
