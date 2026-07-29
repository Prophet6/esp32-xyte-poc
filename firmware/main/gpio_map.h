#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t gpio_map_init(void);
esp_err_t gpio_map_apply_json(const char *json);
esp_err_t gpio_map_get_config_json(char *buf, size_t len);
/** Build telemetries object fragment without outer braces, e.g. "a":true,"b":1 */
esp_err_t gpio_map_sample_telemetries(char *buf, size_t len);
esp_err_t gpio_map_set_output(const char *name, bool value);
esp_err_t gpio_map_values_json(char *buf, size_t len);

#ifdef __cplusplus
}
#endif
