#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WIFI_UI_IDLE = 0,
    WIFI_UI_SCANNING,
    WIFI_UI_CONNECTING,
    WIFI_UI_GOT_IP,
    WIFI_UI_FAILED,
} wifi_ui_state_t;

typedef struct {
    char ssid[33];
    int8_t rssi;
    uint8_t authmode;
} wifi_scan_hit_t;

esp_err_t wifi_manager_init(void);
esp_err_t wifi_manager_start_softap(void);
esp_err_t wifi_manager_start_sta(const char *ssid, const char *password);
esp_err_t wifi_manager_scan(wifi_scan_hit_t *out, size_t max, size_t *count);
wifi_ui_state_t wifi_manager_get_ui_state(void);
const char *wifi_manager_get_last_error(void);
bool wifi_manager_sta_has_ip(void);
void wifi_manager_get_sta_ip(char *buf, size_t len);

#ifdef __cplusplus
}
#endif
