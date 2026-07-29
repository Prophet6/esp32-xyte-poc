#include "nvs_store.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_system.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "nvs_store";
static const char *NS = "xyte";

esp_err_t nvs_store_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    return err;
}

static esp_err_t open_rw(nvs_handle_t *h)
{
    return nvs_open(NS, NVS_READWRITE, h);
}

esp_err_t nvs_store_load_wifi(nvs_wifi_creds_t *out)
{
    if (!out) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));
    nvs_handle_t h;
    esp_err_t err = open_rw(&h);
    if (err != ESP_OK) {
        return err;
    }
    size_t len = sizeof(out->ssid);
    if (nvs_get_str(h, "wifi_ssid", out->ssid, &len) == ESP_OK && out->ssid[0]) {
        len = sizeof(out->password);
        nvs_get_str(h, "wifi_pass", out->password, &len);
        out->present = true;
    }
    nvs_close(h);
    return ESP_OK;
}

esp_err_t nvs_store_save_wifi(const char *ssid, const char *password)
{
    if (!ssid || !ssid[0]) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t h;
    esp_err_t err = open_rw(&h);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_str(h, "wifi_ssid", ssid);
    if (err == ESP_OK) {
        err = nvs_set_str(h, "wifi_pass", password ? password : "");
    }
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err;
}

esp_err_t nvs_store_load_xyte(nvs_xyte_creds_t *out)
{
    if (!out) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));
    out->telemetry_interval_sec = CONFIG_XYTE_DEFAULT_TELEMETRY_INTERVAL_SEC;
    nvs_handle_t h;
    esp_err_t err = open_rw(&h);
    if (err != ESP_OK) {
        return err;
    }
    size_t len;
    len = sizeof(out->cloud_id);
    nvs_get_str(h, "cloud_id", out->cloud_id, &len);
    len = sizeof(out->sn);
    nvs_get_str(h, "sn", out->sn, &len);
    len = sizeof(out->hardware_key);
    if (nvs_get_str(h, "hw_key", out->hardware_key, &len) != ESP_OK) {
        strlcpy(out->hardware_key, CONFIG_XYTE_HARDWARE_KEY, sizeof(out->hardware_key));
    }
    len = sizeof(out->device_id);
    nvs_get_str(h, "device_id", out->device_id, &len);
    len = sizeof(out->access_key);
    nvs_get_str(h, "access_key", out->access_key, &len);
    len = sizeof(out->hub_url);
    nvs_get_str(h, "hub_url", out->hub_url, &len);
    nvs_get_i32(h, "cfg_ver", &out->config_version);
    int32_t interval = 0;
    if (nvs_get_i32(h, "telem_iv", &interval) == ESP_OK && interval >= 5) {
        out->telemetry_interval_sec = interval;
    }
    out->registered = out->device_id[0] && out->access_key[0] && out->hub_url[0];
    nvs_close(h);
    return ESP_OK;
}

esp_err_t nvs_store_save_xyte(const nvs_xyte_creds_t *in)
{
    if (!in) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t h;
    esp_err_t err = open_rw(&h);
    if (err != ESP_OK) {
        return err;
    }
    if (in->cloud_id[0]) {
        nvs_set_str(h, "cloud_id", in->cloud_id);
    }
    if (in->sn[0]) {
        nvs_set_str(h, "sn", in->sn);
    }
    if (in->hardware_key[0]) {
        nvs_set_str(h, "hw_key", in->hardware_key);
    }
    if (in->device_id[0]) {
        nvs_set_str(h, "device_id", in->device_id);
    }
    if (in->access_key[0]) {
        nvs_set_str(h, "access_key", in->access_key);
    }
    if (in->hub_url[0]) {
        nvs_set_str(h, "hub_url", in->hub_url);
    }
    nvs_set_i32(h, "cfg_ver", in->config_version);
    nvs_set_i32(h, "telem_iv", in->telemetry_interval_sec);
    err = nvs_commit(h);
    nvs_close(h);
    return err;
}

esp_err_t nvs_store_load_gpio_json(char *buf, size_t buf_len)
{
    if (!buf || buf_len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    buf[0] = '\0';
    nvs_handle_t h;
    esp_err_t err = open_rw(&h);
    if (err != ESP_OK) {
        return err;
    }
    size_t len = buf_len;
    err = nvs_get_str(h, "gpio_json", buf, &len);
    nvs_close(h);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        strlcpy(buf, "{\"telemetry_interval_sec\":15,\"pins\":[]}", buf_len);
        return ESP_OK;
    }
    return err;
}

esp_err_t nvs_store_save_gpio_json(const char *json)
{
    if (!json) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t h;
    esp_err_t err = open_rw(&h);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_str(h, "gpio_json", json);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err;
}

onboard_phase_t nvs_store_get_onboard_phase(void)
{
    nvs_handle_t h;
    if (open_rw(&h) != ESP_OK) {
        return ONBOARD_WIFI;
    }
    int32_t phase = ONBOARD_WIFI;
    nvs_get_i32(h, "onboard", &phase);
    nvs_close(h);
    if (phase < ONBOARD_WIFI || phase > ONBOARD_DONE) {
        return ONBOARD_WIFI;
    }
    return (onboard_phase_t)phase;
}

esp_err_t nvs_store_set_onboard_phase(onboard_phase_t phase)
{
    nvs_handle_t h;
    esp_err_t err = open_rw(&h);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_i32(h, "onboard", (int32_t)phase);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err;
}

esp_err_t nvs_store_ensure_identity(void)
{
    nvs_xyte_creds_t c;
    ESP_ERROR_CHECK(nvs_store_load_xyte(&c));
    bool dirty = false;
    if (!c.cloud_id[0]) {
        /* UUID-like id from random bytes (not RFC4122-strict; fine for POC). */
        uint8_t b[16];
        esp_fill_random(b, sizeof(b));
        snprintf(c.cloud_id, sizeof(c.cloud_id),
                 "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                 b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11],
                 b[12], b[13], b[14], b[15]);
        dirty = true;
    }
    if (!c.sn[0]) {
        uint8_t mac[6];
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
        snprintf(c.sn, sizeof(c.sn), "S3-%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3],
                 mac[4], mac[5]);
        dirty = true;
    }
    if (dirty) {
        ESP_LOGI(TAG, "identity cloud_id=%s sn=%s", c.cloud_id, c.sn);
        return nvs_store_save_xyte(&c);
    }
    return ESP_OK;
}
