#include "xyte_agent.h"

#include <string.h>

#include <stdbool.h>
#include <stdio.h>

#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gpio_map.h"
#include "nvs_store.h"
#include "wifi_manager.h"
#include "xyte_client.h"

static const char *TAG = "xyte_agent";
static bool s_running;
static bool s_request_register;

void xyte_agent_request_register(void)
{
    s_request_register = true;
}

bool xyte_agent_is_running(void)
{
    return s_running;
}

static void agent_task(void *arg)
{
    (void)arg;
    s_running = true;
    bool first_telem = true;
    ESP_LOGI(TAG, "agent started");

    while (true) {
        nvs_xyte_creds_t creds;
        nvs_store_load_xyte(&creds);
        int interval = creds.telemetry_interval_sec > 0 ? creds.telemetry_interval_sec
                                                       : CONFIG_XYTE_DEFAULT_TELEMETRY_INTERVAL_SEC;

        if (!wifi_manager_sta_has_ip()) {
            vTaskDelay(pdMS_TO_TICKS(2000));
            continue;
        }

        if (s_request_register || !creds.registered) {
            s_request_register = false;
            if (creds.hardware_key[0] && strcmp(creds.hardware_key, "REPLACE_WITH_HARDWARE_KEY") != 0) {
                nvs_xyte_creds_t out = creds;
                xyte_register_result_t r;
                if (xyte_client_register(&creds, &out, &r) == ESP_OK) {
                    creds = out;
                } else {
                    ESP_LOGW(TAG, "register failed: %s", r.message);
                }
            } else {
                ESP_LOGW(TAG, "hardware key not set; skip register");
            }
        }

        if (creds.registered) {
            char telem[1024];
            char gpio_part[768];
            gpio_map_sample_telemetries(gpio_part, sizeof(gpio_part));
            int rssi = 0;
            /* wifi_rssi / uptime always present */
            snprintf(telem, sizeof(telem), "\"uptime_sec\":%llu,\"free_heap\":%u%s%s",
                     (unsigned long long)(xTaskGetTickCount() * portTICK_PERIOD_MS / 1000ULL),
                     (unsigned)esp_get_free_heap_size(), gpio_part[0] ? "," : "", gpio_part);
            (void)rssi;
            xyte_telemetry_result_t tr;
            xyte_client_send_telemetry(&creds, "online", telem, first_telem, &tr);
            first_telem = false;
            if (tr.config_version > creds.config_version) {
                /* Full Get Config in a later PR; phase 1 logs only. */
                ESP_LOGI(TAG, "cloud config_version=%d local=%d", tr.config_version, (int)creds.config_version);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(interval * 1000));
    }
}

esp_err_t xyte_agent_start(void)
{
    if (s_running) {
        return ESP_OK;
    }
    BaseType_t ok = xTaskCreate(agent_task, "xyte_agent", 8192, NULL, 5, NULL);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
