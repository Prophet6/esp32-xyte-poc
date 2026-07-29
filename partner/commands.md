# Model supported commands

Define these on the Partner Portal model (**Supported Commands**). Firmware handlers live in `xyte_agent` / `gpio_map`.

## `reboot`

- **Description:** Restart the ESP32.  
- **Parameters:** none  
- **Firmware:** `esp_restart()` after reporting command `done`.

## `set_gpio`

- **Description:** Set a configured digital output by name.  
- **Parameters:**
  - `name` (string, required) — pin map `name`
  - `value` (boolean, required) — desired level (pre-invert if pin has `invert`)
- **Errors:** unknown name, pin not `output` mode

## `pulse_gpio`

- **Description:** Pulse an output high (or inverted sense) for N milliseconds.  
- **Parameters:**
  - `name` (string, required)
  - `ms` (integer, required, 1–60000)
- **Firmware:** set active → delay → restore previous level

## Future

- `set_pwm` — duty for PWM mode pins  
- `apply_config` — force re-read of cloud config  
