#include "wifi_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs_store.h"

static const char *TAG = "wifi_mgr";

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT BIT1

static EventGroupHandle_t s_wifi_events;
static wifi_ui_state_t s_ui_state = WIFI_UI_IDLE;
static char s_last_error[96];
static int s_retry;
static esp_netif_t *s_sta_netif;
static esp_netif_t *s_ap_netif;

static void set_error(const char *msg)
{
    strlcpy(s_last_error, msg ? msg : "unknown", sizeof(s_last_error));
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        /* connect issued separately */
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_ui_state == WIFI_UI_CONNECTING && s_retry < 5) {
            s_retry++;
            esp_wifi_connect();
            ESP_LOGW(TAG, "retry STA connect %d", s_retry);
        } else if (s_ui_state == WIFI_UI_CONNECTING) {
            s_ui_state = WIFI_UI_FAILED;
            set_error("Association failed or wrong password");
            xEventGroupSetBits(s_wifi_events, WIFI_FAIL_BIT);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "got ip: " IPSTR, IP2STR(&event->ip_info.ip));
        s_retry = 0;
        s_ui_state = WIFI_UI_GOT_IP;
        set_error("");
        xEventGroupSetBits(s_wifi_events, WIFI_CONNECTED_BIT);
    }
}

esp_err_t wifi_manager_init(void)
{
    s_wifi_events = xEventGroupCreate();
    set_error("");
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_sta_netif = esp_netif_create_default_wifi_sta();
    s_ap_netif = esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &on_wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &on_wifi_event, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    return ESP_OK;
}

esp_err_t wifi_manager_start_softap(void)
{
    wifi_config_t ap = {0};
    strlcpy((char *)ap.ap.ssid, CONFIG_XYTE_SOFTAP_SSID, sizeof(ap.ap.ssid));
    ap.ap.ssid_len = strlen(CONFIG_XYTE_SOFTAP_SSID);
    ap.ap.channel = 1;
    ap.ap.max_connection = 4;
    if (strlen(CONFIG_XYTE_SOFTAP_PASSWORD) >= 8) {
        strlcpy((char *)ap.ap.password, CONFIG_XYTE_SOFTAP_PASSWORD, sizeof(ap.ap.password));
        ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    } else {
        ap.ap.authmode = WIFI_AUTH_OPEN;
    }

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "SoftAP SSID=%s URL=http://192.168.4.1/", CONFIG_XYTE_SOFTAP_SSID);
    return ESP_OK;
}

esp_err_t wifi_manager_start_sta(const char *ssid, const char *password)
{
    if (!ssid || !ssid[0]) {
        return ESP_ERR_INVALID_ARG;
    }
    s_retry = 0;
    s_ui_state = WIFI_UI_CONNECTING;
    set_error("");
    xEventGroupClearBits(s_wifi_events, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);

    wifi_config_t sta = {0};
    strlcpy((char *)sta.sta.ssid, ssid, sizeof(sta.sta.ssid));
    strlcpy((char *)sta.sta.password, password ? password : "", sizeof(sta.sta.password));
    sta.sta.threshold.authmode = password && password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        s_ui_state = WIFI_UI_FAILED;
        set_error("esp_wifi_connect failed");
        return err;
    }
    return nvs_store_save_wifi(ssid, password ? password : "");
}

esp_err_t wifi_manager_scan(wifi_scan_hit_t *out, size_t max, size_t *count)
{
    if (!out || !count || max == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    *count = 0;
    s_ui_state = WIFI_UI_SCANNING;
    wifi_scan_config_t sc = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
    };
    esp_err_t err = esp_wifi_scan_start(&sc, true);
    if (err != ESP_OK) {
        s_ui_state = WIFI_UI_IDLE;
        set_error("scan failed");
        return err;
    }
    uint16_t ap_num = 0;
    esp_wifi_scan_get_ap_num(&ap_num);
    if (ap_num == 0) {
        s_ui_state = WIFI_UI_IDLE;
        return ESP_OK;
    }
    wifi_ap_record_t *recs = calloc(ap_num, sizeof(wifi_ap_record_t));
    if (!recs) {
        s_ui_state = WIFI_UI_IDLE;
        return ESP_ERR_NO_MEM;
    }
    err = esp_wifi_scan_get_ap_records(&ap_num, recs);
    if (err == ESP_OK) {
        size_t n = ap_num < max ? ap_num : max;
        for (size_t i = 0; i < n; i++) {
            strlcpy(out[i].ssid, (const char *)recs[i].ssid, sizeof(out[i].ssid));
            out[i].rssi = recs[i].rssi;
            out[i].authmode = recs[i].authmode;
        }
        *count = n;
    }
    free(recs);
    if (s_ui_state == WIFI_UI_SCANNING) {
        s_ui_state = WIFI_UI_IDLE;
    }
    return err;
}

wifi_ui_state_t wifi_manager_get_ui_state(void)
{
    return s_ui_state;
}

const char *wifi_manager_get_last_error(void)
{
    return s_last_error;
}

bool wifi_manager_sta_has_ip(void)
{
    return s_ui_state == WIFI_UI_GOT_IP;
}

void wifi_manager_get_sta_ip(char *buf, size_t len)
{
    if (!buf || len == 0) {
        return;
    }
    buf[0] = '\0';
    if (!s_sta_netif) {
        return;
    }
    esp_netif_ip_info_t ip;
    if (esp_netif_get_ip_info(s_sta_netif, &ip) == ESP_OK) {
        snprintf(buf, len, IPSTR, IP2STR(&ip.ip));
    }
}
