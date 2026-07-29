# Mock Xyte server (optional)

Offline stub for registration/telemetry while Partner keys are unavailable.

Not implemented in PR1 scaffold — placeholder for a later small Python/FastAPI or Node HTTPS mock that returns:

- Register → `id`, `access_key`, `hub_url`
- Telemetry → `{ "success": true, "command": false, "config_version": 0, "space_data_version": 0 }`
