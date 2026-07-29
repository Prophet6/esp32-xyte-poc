#include "gpio_map.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "nvs_store.h"

static const char *TAG = "gpio_map";

#define MAX_PINS 16

typedef enum { PIN_INPUT = 0, PIN_OUTPUT, PIN_ADC } pin_mode_t;

typedef struct {
    char name[32];
    int gpio;
    pin_mode_t mode;
    bool invert;
    bool default_level;
    bool configured;
} pin_entry_t;

static pin_entry_t s_pins[MAX_PINS];
static int s_pin_count;
static char s_config_json[NVS_GPIO_CFG_MAX];
static adc_oneshot_unit_handle_t s_adc;

static bool pin_allowed(int gpio)
{
    /* Conservative allow-list for S3 modules; expand carefully. */
    static const int allow[] = {1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 21, 38, 39, 40, 41, 42};
    for (size_t i = 0; i < sizeof(allow) / sizeof(allow[0]); i++) {
        if (allow[i] == gpio) {
            return true;
        }
    }
    return false;
}

esp_err_t gpio_map_init(void)
{
    memset(s_pins, 0, sizeof(s_pins));
    s_pin_count = 0;
    nvs_store_load_gpio_json(s_config_json, sizeof(s_config_json));
    return gpio_map_apply_json(s_config_json);
}

static void clear_pins(void)
{
    for (int i = 0; i < s_pin_count; i++) {
        if (s_pins[i].configured && s_pins[i].mode != PIN_ADC) {
            gpio_reset_pin(s_pins[i].gpio);
        }
    }
    memset(s_pins, 0, sizeof(s_pins));
    s_pin_count = 0;
}

esp_err_t gpio_map_apply_json(const char *json)
{
    if (!json) {
        return ESP_ERR_INVALID_ARG;
    }
    cJSON *root = cJSON_Parse(json);
    if (!root) {
        ESP_LOGE(TAG, "invalid gpio json");
        return ESP_ERR_INVALID_ARG;
    }

    clear_pins();

    cJSON *pins = cJSON_GetObjectItem(root, "pins");
    if (cJSON_IsArray(pins)) {
        int n = cJSON_GetArraySize(pins);
        if (n > MAX_PINS) {
            n = MAX_PINS;
        }
        for (int i = 0; i < n; i++) {
            cJSON *p = cJSON_GetArrayItem(pins, i);
            const cJSON *name = cJSON_GetObjectItem(p, "name");
            const cJSON *gpio = cJSON_GetObjectItem(p, "gpio");
            const cJSON *mode = cJSON_GetObjectItem(p, "mode");
            if (!cJSON_IsString(name) || !cJSON_IsNumber(gpio) || !cJSON_IsString(mode)) {
                continue;
            }
            int g = gpio->valueint;
            if (!pin_allowed(g)) {
                ESP_LOGW(TAG, "skip unsafe gpio %d", g);
                continue;
            }
            pin_entry_t *e = &s_pins[s_pin_count];
            strlcpy(e->name, name->valuestring, sizeof(e->name));
            e->gpio = g;
            e->invert = cJSON_IsTrue(cJSON_GetObjectItem(p, "invert"));
            e->default_level = cJSON_IsTrue(cJSON_GetObjectItem(p, "default"));
            if (strcmp(mode->valuestring, "output") == 0) {
                e->mode = PIN_OUTPUT;
            } else if (strcmp(mode->valuestring, "adc") == 0) {
                e->mode = PIN_ADC;
            } else {
                e->mode = PIN_INPUT;
            }

            if (e->mode == PIN_INPUT || e->mode == PIN_OUTPUT) {
                gpio_config_t io = {
                    .pin_bit_mask = 1ULL << e->gpio,
                    .mode = e->mode == PIN_OUTPUT ? GPIO_MODE_INPUT_OUTPUT : GPIO_MODE_INPUT,
                    .pull_up_en = GPIO_PULLUP_DISABLE,
                    .pull_down_en = GPIO_PULLDOWN_DISABLE,
                    .intr_type = GPIO_INTR_DISABLE,
                };
                const cJSON *pull = cJSON_GetObjectItem(p, "pull");
                if (cJSON_IsString(pull)) {
                    if (strcmp(pull->valuestring, "up") == 0) {
                        io.pull_up_en = GPIO_PULLUP_ENABLE;
                    } else if (strcmp(pull->valuestring, "down") == 0) {
                        io.pull_down_en = GPIO_PULLDOWN_ENABLE;
                    }
                }
                if (gpio_config(&io) == ESP_OK) {
                    e->configured = true;
                    if (e->mode == PIN_OUTPUT) {
                        int level = e->default_level ? 1 : 0;
                        if (e->invert) {
                            level = !level;
                        }
                        gpio_set_level(e->gpio, level);
                    }
                }
            } else {
                e->configured = true; /* ADC mapping filled in later PR */
            }
            s_pin_count++;
        }
    }

    char *printed = cJSON_PrintUnformatted(root);
    if (printed) {
        strlcpy(s_config_json, printed, sizeof(s_config_json));
        nvs_store_save_gpio_json(s_config_json);
        cJSON_free(printed);
    }
    cJSON_Delete(root);
    ESP_LOGI(TAG, "applied %d pins", s_pin_count);
    return ESP_OK;
}

esp_err_t gpio_map_get_config_json(char *buf, size_t len)
{
    if (!buf || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    strlcpy(buf, s_config_json[0] ? s_config_json : "{\"telemetry_interval_sec\":15,\"pins\":[]}", len);
    return ESP_OK;
}

esp_err_t gpio_map_sample_telemetries(char *buf, size_t len)
{
    if (!buf || len < 4) {
        return ESP_ERR_INVALID_ARG;
    }
    size_t used = 0;
    buf[0] = '\0';
    for (int i = 0; i < s_pin_count; i++) {
        pin_entry_t *e = &s_pins[i];
        if (!e->configured) {
            continue;
        }
        char piece[80];
        if (e->mode == PIN_ADC) {
            snprintf(piece, sizeof(piece), "%s\"%s\":0", used ? "," : "", e->name);
        } else {
            int level = gpio_get_level(e->gpio);
            if (e->invert) {
                level = !level;
            }
            snprintf(piece, sizeof(piece), "%s\"%s\":%s", used ? "," : "", e->name, level ? "true" : "false");
        }
        size_t pl = strlen(piece);
        if (used + pl + 1 >= len) {
            break;
        }
        memcpy(buf + used, piece, pl + 1);
        used += pl;
    }
    return ESP_OK;
}

esp_err_t gpio_map_set_output(const char *name, bool value)
{
    if (!name) {
        return ESP_ERR_INVALID_ARG;
    }
    for (int i = 0; i < s_pin_count; i++) {
        if (strcmp(s_pins[i].name, name) == 0) {
            if (s_pins[i].mode != PIN_OUTPUT || !s_pins[i].configured) {
                return ESP_ERR_INVALID_STATE;
            }
            int level = value ? 1 : 0;
            if (s_pins[i].invert) {
                level = !level;
            }
            return gpio_set_level(s_pins[i].gpio, level);
        }
    }
    return ESP_ERR_NOT_FOUND;
}

esp_err_t gpio_map_values_json(char *buf, size_t len)
{
    if (!buf || len < 3) {
        return ESP_ERR_INVALID_ARG;
    }
    char inner[1024];
    gpio_map_sample_telemetries(inner, sizeof(inner));
    snprintf(buf, len, "{%s}", inner);
    return ESP_OK;
}
