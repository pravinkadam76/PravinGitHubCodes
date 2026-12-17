# PocketGPT v2.7 — Pinned dependency preparation package

Firmware is updated from the user-verified v2.3 build with a persistent LAN dashboard, selectable Realtime model, private setup portal and 75% volume default. Existing credentials migrate automatically. The setup portal, stored Wi-Fi and API credentials, and standalone operation remain intact. No secret key is included. **For an already installed v2.3/v2.4 firmware, follow README.md first and retain your installed dependencies.**

**Important:** Binary library downloads are blocked in the preparation environment. This ZIP contains the revised firmware, exact release URLs, a version manifest, and download scripts, not the three actual upstream library ZIP files. The scripts create the complete archive on your development computer. The board platform is installed separately, not bundled. No computer or Python process is needed when the flashed device is operating.

## 1. Obtain exact library archives

Extract this package completely. On Windows, double-click `Download_Libraries_Windows.cmd`. It runs a local PowerShell script using a process-only execution-policy override, downloads the three official Arduino Library Manager archives via HTTPS, checks their library.properties name/version, computes SHA-256 fingerprints and creates `PocketGPT_v2.7_With_All_Library_ZIPs.zip` in the parent directory. Read the script before running it. Alternatively run `python download_libraries.py` (Python 3.8+; on macOS/Linux use `python3`). The Python option also checks ZIP CRC integrity. Fingerprints record the downloaded files; they are not independent publisher signatures. Both scripts require internet once. If a download fails, no new complete archive is published.

Manual fallback: download these exact files into `Library_ZIPs`:

- [WebSockets 2.6.1](https://downloads.arduino.cc/libraries/github.com/Links2004/WebSockets-2.6.1.zip)
- [ArduinoJson 6.21.5](https://downloads.arduino.cc/libraries/github.com/bblanchon/ArduinoJson-6.21.5.zip)
- [Adafruit NeoPixel 1.12.5](https://downloads.arduino.cc/libraries/github.com/adafruit/Adafruit_NeoPixel-1.12.5.zip)

## 2. Arduino IDE installation

Install esp32 by Espressif Systems **2.0.17** using Boards Manager. If not listed, add `https://espressif.github.io/arduino-esp32/package_esp32_index.json` in Preferences. WiFi, WiFiClientSecure, Wire, WebServer, ESPmDNS, DNSServer, Preferences, FS, LittleFS, legacy I2S and mbedTLS are part of the platform. Do not install separate copies. No M5Atom, M5Unified or WiFiManager library is required by this firmware.

If other versions of the three external libraries are installed, remove or move those copies out of the sketchbook libraries directory first; avoid disturbing unrelated projects without a backup. In Arduino IDE use Sketch > Include Library > Add .ZIP Library for each of the three ZIPs. Don't unzip the library archives before using that menu. Check the installed versions in Library Manager. Do not select update-all afterward.

Open `PocketGPT/PocketGPT.ino`. Select ESP32 Dev Module (the board used for the successful v2.3 installation), Default partition scheme, upload speed 115200. Enable verbose compilation in Preferences and click Verify. Inspect the library version/path summary and platform path (2.0.17). If default partition does not fit the compiled program, consider No OTA (Large APP) after checking available LittleFS space; do not select Minimal SPIFFS because the audio buffers require approximately 1,189 KiB (1,217,536 bytes). See README.md for operation and setup.

## 3. Optional reproducible CLI build

With Arduino CLI installed and internet available for the first build:

```
arduino-cli compile --profile atom_echo PocketGPT
```

The included sketch.yaml pins the board platform and all three external dependencies. Arduino CLI profile mode resolves libraries from its own managed environment, independently of IDE installations. This is an alternative to the manual ZIP installation, not a required runtime dependency.

## Verification limits

Release names and versions were verified against upstream library.properties; the WebSockets 2.6.1 header exposes the TLS and send methods used by this firmware. The version combination is selected to match the existing source, not a certified build matrix. Neither the full firmware nor the PowerShell downloader was executed in this environment (Arduino compiler and PowerShell unavailable). No actual hardware or API test was performed. Pinning versions reduces mismatch risk but cannot guarantee a successful compile or runtime operation.

## Wake word and OLED

See WAKE_WORD_AND_OLED.md for GPIO26/GPIO32 I2C wiring, three-phrase enrollment, activation and validation limitations. No new external libraries.

For the reported missed wake phrase, start with WAKE_TROUBLESHOOTING.md. No new dependencies; existing settings and v2.6 voice templates are retained on an upgrade without erasing flash.
