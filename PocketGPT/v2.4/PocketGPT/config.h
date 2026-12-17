#pragma once
// Wi-Fi, API key, assistant name, voice, gain, volume and length are set on the portal.
#define OPENAI_MODEL "gpt-realtime-2.4-mini"
#define OWNER_NAME "Pravin"
#define MAX_TURNS_PER_BOOT 50
// Default settings are defined in device_settings.h (volume 75%, mic 2x, Marin, balanced).
// Direct TLS+RFC6455 client (the working v2.3 transport).
#define USE_DIRECT_WEBSOCKET 1
