# SoftAP onboarding UX

First-boot (or missing STA credentials) starts SoftAP and serves a tabbed setup UI at `http://192.168.4.1/`.

## Tab rules

- Tabs are shown left → right: **Wi‑Fi** | **Xyte** | **GPIO**.  
- Users may always navigate **back** to a completed tab.  
- A **forward** tab is **disabled** until the previous tab’s requirements are satisfied.  
- Progress is persisted in NVS so a power loss mid-setup can resume.

## Tab 1 — Wi‑Fi

**Goal:** Join the target LAN as STA.

| UI element | Behavior |
|------------|----------|
| SSID list | Populated from `wifi scan` API; refresh button |
| Manual SSID | Text field if network is hidden |
| Password | Password field |
| Connect | Starts STA association using SoftAP still up (or temporary dual mode) |

**Validation popup (required):**

- On Connect, show a modal for **5–10 seconds** with live status: scanning/associating/got IP / failed.  
- On **success** (got IP + optional ping/gateway check): mark tab complete, enable **Xyte** tab, auto-advance optional.  
- On **failure**: keep modal dismissible with error text; Wi‑Fi tab remains incomplete.

**Complete when:** STA has IP and credentials stored in NVS.

## Tab 2 — Xyte connection / configuration

**Goal:** Configure and show live Xyte integration status.

| UI element | Behavior |
|------------|----------|
| Hardware key | Editable (stored securely in NVS; masked after save) |
| Serial number | Editable; default from factory/efuse-derived value |
| Cloud ID | Display + copy; generate if missing |
| Hub URL / device ID | Read-only after register |
| Status chips | Realtime: STA link, DNS, entry.xyte.io reachability, register state, last telemetry HTTP code, claim hint (`space_data_version`) |
| Register / Retry | Triggers registration or reconnect agent |
| Poll interval | Editable telemetry interval (seconds) |

Fields that are safe to edit update NVS immediately (debounced). Status indicators refresh via short-poll JSON API (`/api/status`) every 1–2 s while the page is open.

**Complete when:** Device has valid Xyte credentials (`device_id` + `access_key` + `hub_url`) and at least one successful telemetry (or successful register + optional “skip live check” for offline lab — default requires register success).

## Tab 3 — GPIO configuration

**Goal:** Define the pin map and exercise pins locally before/while cloud sync.

| UI element | Behavior |
|------------|----------|
| Pin table | name, gpio, mode (`input`/`output`/`adc`), pull, invert, default |
| Add / remove row | Cap ≤ 16 pins; reject unsafe GPIOs |
| Live values | For inputs/ADC: stream samples; for outputs: toggle / set |
| Apply | Writes config to NVS and applies drivers; may push Set Config to Xyte if online |
| Lua window (basic) | Optional stretch: small editor + Run for simple scripts (e.g. map pin combinations). Sandboxed; no network APIs. |

**Complete when:** At least one valid pin is configured and applied without error (or explicit “finish with empty map” for telemetry-only demo).

## API surface (device HTTP)

| Method | Path | Purpose |
|--------|------|---------|
| GET | `/` | SPA / multi-tab HTML |
| GET | `/api/wifi/scan` | JSON list of SSIDs |
| POST | `/api/wifi/connect` | `{ssid,password}` → start connect; client polls status |
| GET | `/api/wifi/status` | association / IP / error |
| GET | `/api/status` | aggregate connectivity + Xyte flags |
| GET/PUT | `/api/xyte/config` | editable Xyte fields |
| POST | `/api/xyte/register` | force register |
| GET/PUT | `/api/gpio/config` | pin map JSON |
| GET | `/api/gpio/values` | live sample snapshot |
| POST | `/api/gpio/set` | set output by name |
| POST | `/api/gpio/lua` | (stretch) run script |

## SoftAP lifecycle

1. No STA credentials → start SoftAP + HTTP.  
2. After Wi‑Fi tab success, keep SoftAP until onboarding complete (or timeout), so user can finish Xyte/GPIO on phone still associated to SoftAP **or** reconnect to lab Wi‑Fi and open device STA IP (mDNS optional: `esp32-xyte.local`).  
3. After full onboarding, stop SoftAP by default; hold BOOT button 5 s to re-enter setup.

## UX notes

- Mobile-first layout (phone during SoftAP is common).  
- High-contrast status: green / amber / red chips.  
- Never show full `access_key` after save (last 4 chars only).  
