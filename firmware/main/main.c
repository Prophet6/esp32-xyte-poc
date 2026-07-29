#include "esp_log.h"
#include "gpio_map.h"
#include "nvs_store.h"
#include "web_ui.h"
#include "wifi_manager.h"
#include "xyte_agent.h"
#include "xyte_client.h"

static const char *TAG = "main";

void app_main(void)
{
    ESP_LOGI(TAG, "esp32-xyte-poc fw=%s", CONFIG_XYTE_FIRMWARE_VERSION);
    ESP_ERROR_CHECK(nvs_store_init());
    ESP_ERROR_CHECK(nvs_store_ensure_identity());
    ESP_ERROR_CHECK(wifi_manager_init());
    ESP_ERROR_CHECK(gpio_map_init());
    ESP_ERROR_CHECK(xyte_client_init());

    nvs_wifi_creds_t wifi;
    nvs_store_load_wifi(&wifi);

    /* Always start SoftAP+STA during POC so onboarding UI remains reachable. */
    ESP_ERROR_CHECK(wifi_manager_start_softap());
    if (wifi.present) {
        wifi_manager_start_sta(wifi.ssid, wifi.password);
    }

    ESP_ERROR_CHECK(web_ui_start());
    ESP_ERROR_CHECK(xyte_agent_start());

    nvs_xyte_creds_t xyte;
    nvs_store_load_xyte(&xyte);
    ESP_LOGI(TAG, "Claim identity cloud_id=%s sn=%s", xyte.cloud_id, xyte.sn);
    ESP_LOGI(TAG, "Open http://192.168.4.1/ on SoftAP '%s'", CONFIG_XYTE_SOFTAP_SSID);
}
