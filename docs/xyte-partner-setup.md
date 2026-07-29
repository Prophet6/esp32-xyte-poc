# Xyte Partner Portal setup

Follow Xyte’s [Cloudify your 1st device](https://dev.xyte.io/reference/create-custom-models) guide. Summary for this POC:

## 1. Create model

1. Open the [Partners Portal](https://partners.xyte.io/) (or onboarding via [welcome.xyte.io](http://welcome.xyte.io)).  
2. **Models → Add Model** — e.g. `ESP32-S3 GPIO Bridge`.  
3. Open **Hardware Keys** and copy the key.  
4. Store it only in NVS via SoftAP **Xyte** tab or local `secrets.h` (gitignored).

## 2. Authentication

Prefer **cloud_id** authentication for the POC. The firmware generates and stores a `cloud_id` and prints it on UART / Xyte tab for claiming.

## 3. Config schema

Paste `partner/config-schema.json` into the model’s **Config Schema** tab (JSON Schema draft-07). This drives the portal form for the pin map and telemetry interval.

## 4. Commands

Define at least:

| Name | Parameters |
|------|------------|
| `reboot` | none |
| `set_gpio` | `name` (string), `value` (boolean) |
| `pulse_gpio` | `name` (string), `ms` (integer) |

See `partner/commands.md`.

## 5. Claim in Customer Portal

1. Visit the lab customer portal.  
2. Add device → select model → paste `cloud_id`.  
3. Confirm telemetries appear (system keys + GPIO names).

## 6. Device APIs used

| API | Base |
|-----|------|
| Register | `https://entry.xyte.io/v1/devices` |
| Telemetry / command / config | `{hub_url}/v1/devices/{id}/...` |
| Auth header | `Authorization: {access_key}` |

Reference: [dev.xyte.io](https://dev.xyte.io/reference/start).
