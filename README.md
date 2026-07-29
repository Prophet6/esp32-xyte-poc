# esp32-xyte-poc

Proof of concept: turn an **ESP32-S3-N16R8** into a **native [Xyte](https://www.xyte.ai/) device** so GPIO can be configured, monitored, and controlled from the Xyte cloud.

This is **not** Xyte’s commercial Connect+ Edge appliance. The board registers as a first-class Xyte Device (HTTPS Register → Telemetry → Commands → Config).

## Features (planned / scaffold)

| Area | Description |
|------|-------------|
| SoftAP onboarding | Captive-style web UI with **Wi‑Fi → Xyte → GPIO** tabs |
| Native Xyte agent | ESP-IDF client: register, telemetry, commands, config |
| Configurable pin map | JSON config (portal + local UI); input / output / ADC |
| Local GPIO tools | Live pin status + basic value control; Lua sandbox (stretch) |

## Hardware

- **ESP32-S3-N16R8** (16 MB flash, 8 MB PSRAM)
- USB serial for flash/monitor
- Lab Wi‑Fi for STA after onboarding

## SoftAP onboarding (3 tabs)

On first boot (or when Wi‑Fi is missing), the device starts a SoftAP and serves a setup UI:

1. **Wi‑Fi** — scan/select SSID + password; validate connection (status popup ~5–10 s); unlock next tab only on success  
2. **Xyte** — realtime connection/config fields and status indicators (provisioning hub, register, claim identity)  
3. **GPIO** — configure pin map; basic value manipulation; optional simple Lua window for advanced mapping  

Tabs stay along the top. You can always go **back**. **Next** tabs enable only when the current tab’s requirements are met.

Default SoftAP (subject to change in firmware):

- SSID: `ESP32-XYTE-Setup`  
- Open or printed password on UART  
- URL: `http://192.168.4.1/`

## Repository layout

```
esp32-xyte-poc/
├── docs/                 # Architecture, partner setup, pin safety, onboarding
├── partner/              # Xyte model config schema + command notes
├── firmware/             # ESP-IDF project
└── tools/                # Optional mock Xyte server
```

## Build & flash (ESP-IDF 5.x)

```bash
cd firmware
idf.py set-target esp32s3
idf.py menuconfig   # Wi‑Fi defaults optional; SoftAP is primary onboarding
idf.py build
idf.py -p COMx flash monitor
```

Replace `COMx` with your serial port. Requires [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/get-started/) 5.x.

## Xyte Partner Portal (manual)

1. Create a partner account / model (see [docs/xyte-partner-setup.md](docs/xyte-partner-setup.md)).  
2. Copy the model **hardware key** into local secrets (never commit).  
3. Flash firmware, complete SoftAP onboarding, claim the device in the Customer Portal using the printed `cloud_id` / serial.

## Secrets

- Never commit `hardware_key`, Wi‑Fi passwords, or device `access_key`.  
- Use `firmware/main/secrets.example.h` as a template; keep real values in NVS or a gitignored `secrets.h`.  
- `_archive/` is local archival only and is gitignored.

## License

MIT — see [LICENSE](LICENSE).

## Docs

- [Architecture](docs/architecture.md)  
- [SoftAP onboarding UX](docs/onboarding-softap.md)  
- [Xyte partner setup](docs/xyte-partner-setup.md)  
- [Pin safety](docs/pin-safety.md)  
