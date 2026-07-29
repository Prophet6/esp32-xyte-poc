#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NVS_WIFI_SSID_MAX 32
#define NVS_WIFI_PASS_MAX 64
#define NVS_CLOUD_ID_MAX 64
#define NVS_SN_MAX 64
#define NVS_DEVICE_ID_MAX 64
#define NVS_ACCESS_KEY_MAX 128
#define NVS_HUB_URL_MAX 128
#define NVS_HW_KEY_MAX 128
#define NVS_GPIO_CFG_MAX 4096

typedef struct {
    char ssid[NVS_WIFI_SSID_MAX];
    char password[NVS_WIFI_PASS_MAX];
    bool present;
} nvs_wifi_creds_t;

typedef struct {
    char cloud_id[NVS_CLOUD_ID_MAX];
    char sn[NVS_SN_MAX];
    char hardware_key[NVS_HW_KEY_MAX];
    char device_id[NVS_DEVICE_ID_MAX];
    char access_key[NVS_ACCESS_KEY_MAX];
    char hub_url[NVS_HUB_URL_MAX];
    int32_t config_version;
    int32_t telemetry_interval_sec;
    bool registered;
} nvs_xyte_creds_t;

typedef enum {
    ONBOARD_WIFI = 0,
    ONBOARD_XYTE = 1,
    ONBOARD_GPIO = 2,
    ONBOARD_DONE = 3,
} onboard_phase_t;

esp_err_t nvs_store_init(void);

esp_err_t nvs_store_load_wifi(nvs_wifi_creds_t *out);
esp_err_t nvs_store_save_wifi(const char *ssid, const char *password);

esp_err_t nvs_store_load_xyte(nvs_xyte_creds_t *out);
esp_err_t nvs_store_save_xyte(const nvs_xyte_creds_t *in);

esp_err_t nvs_store_load_gpio_json(char *buf, size_t buf_len);
esp_err_t nvs_store_save_gpio_json(const char *json);

onboard_phase_t nvs_store_get_onboard_phase(void);
esp_err_t nvs_store_set_onboard_phase(onboard_phase_t phase);

/** Ensure cloud_id / sn exist; generate if missing. */
esp_err_t nvs_store_ensure_identity(void);

#ifdef __cplusplus
}
#endif
