# Architecture

## Overview

The ESP32-S3 runs ESP-IDF firmware that:

1. Onboards via **SoftAP + multi-tab web UI** (Wi‑Fi, Xyte, GPIO).  
2. Connects as a STA to the lab network.  
3. Registers with Xyte, then loops: sample GPIO → telemetry → handle commands/config.

```
┌──────────────────────────────────────────────────────────┐
│ ESP32-S3-N16R8                                           │
│                                                          │
│  SoftAP + HTTP UI  ──► NVS (wifi, xyte creds, pin map)   │
│         │                                                │
│         ▼                                                │
│  STA Wi‑Fi ──► xyte_agent (FreeRTOS)                     │
│                  │                                       │
│  gpio_map ◄──────┼── config apply / commands             │
│                  ▼                                       │
│             xyte_client (HTTPS)                          │
└──────────────────┼───────────────────────────────────────┘
                   │ device-initiated HTTPS
                   ▼
         entry.xyte.io  →  hub_url endpoints
                   │
                   ▼
         Partner Model / Customer Portal
```

## Xyte device loop

1. **Register** (once): `POST https://entry.xyte.io/v1/devices` with `hardware_key`, `sn`, `firmware_version`, `cloud_id` (or MAC). Persist `id`, `access_key`, `hub_url` in NVS.  
2. **Telemetry** (every N seconds): `POST {hub_url}/v1/devices/{id}/telemetry` with `Authorization: {access_key}`.  
3. If `command == true` → Get Command → execute → Update Command.  
4. If `config_version` advanced → Get Config → apply pin map → Update Device.  

All cloud traffic is **device-initiated**. The server never opens inbound connections to the ESP32.

## Modules

| Module | Role |
|--------|------|
| `wifi_manager` | SoftAP + STA; scan; credentials in NVS |
| `web_ui` | HTTP server: tabbed onboarding + status APIs |
| `nvs_store` | Xyte credentials, config version, pin map blob |
| `xyte_client` | Register, telemetry, command, config HTTPS calls |
| `xyte_agent` | FreeRTOS orchestration loop |
| `gpio_map` | Parse pin map; sample/drive pins; validate allow-list |
| `lua_bridge` (stretch) | Minimal Lua for advanced local GPIO scripts |

## Security notes

- SoftAP is for **initial setup** in a trusted physical location.  
- Prefer rotating / one-time SoftAP passwords printed on UART.  
- Never log full `access_key` after first register.  
- Public repo must not contain real hardware keys or PATs.  
