#pragma once
// Non-secret tuning only. Wi-Fi and API credentials are entered via setup portal.
#define OPENAI_MODEL "gpt-realtime-2.1-mini"
#define OPENAI_VOICE "marin"
#define OWNER_NAME "Pravin"
#define MIC_GAIN 2
#define SPEAKER_PERCENT 98
#define MAX_TURNS_PER_BOOT 50

// Direct TLS+RFC6455 client (default). Set 0 to compare original WebSockets library.
#define USE_DIRECT_WEBSOCKET 1
