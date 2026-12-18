#pragma once
// Wi-Fi, API key, assistant name, voice, gain, volume and length are set on the portal.
// Model is selected from the allowlist in device_settings.h via the browser.
#define OWNER_NAME "Pravin"
#define MAX_TURNS_PER_BOOT 50
// Default settings are defined in device_settings.h (volume 75%, mic 2x, Marin, balanced).
// Direct TLS+RFC6455 client (the working v2.3 transport).
#define USE_DIRECT_WEBSOCKET 1

// Set to 0 and rebuild to force the v2.7-style full reply buffer for comparison.
#define ENABLE_STREAMING_PLAYBACK 1

// Warm secure Realtime session once before listening on a normal boot.
// Disable for an A/B comparison or if the network is unreliable.
#define PRECONNECT_ON_BOOT 1
