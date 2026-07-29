# ESP32-S3 pin safety

When building the configurable pin map, reject or warn on pins that can brick boot or conflict with USB.

## Avoid as general GPIO in examples

| GPIO | Reason |
|------|--------|
| 0 | Strapping (boot mode) |
| 3 | Strapping / JTAG related on some designs |
| 45, 46 | Strapping |
| 19, 20 | USB-JTAG/Serial on many S3 DevKits |
| 26–32 | Often SPI flash/PSRAM on modules — **do not use** on N16R8 modules |

## Prefer for POC demos

- Digital I/O: 1–8, 9–14, 15–18, 21, 38–42 (verify against your exact DevKit silkscreen).  
- ADC: ADC1 channels only when Wi‑Fi is active (ADC2 is constrained with Wi‑Fi).  

## Firmware rules

- Allow-list pins in `gpio_map` before applying config.  
- Cap pin count (e.g. 16).  
- Fail soft: log error, skip bad pin, keep remaining map.  
- Document board-specific overrides in a future `boards/` note if multiple modules are supported.  
