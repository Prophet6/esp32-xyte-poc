#include "web_ui.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "gpio_map.h"
#include "nvs_store.h"
#include "wifi_manager.h"
#include "xyte_agent.h"
#include "xyte_client.h"

static const char *TAG = "web_ui";
static httpd_handle_t s_server;

/* Embedded by CMake EMBED_FILES (path separators and dots → underscores) */
extern const uint8_t index_html_start[] asm("_binary_www_index_html_start");
extern const uint8_t index_html_end[] asm("_binary_www_index_html_end");
extern const uint8_t app_js_start[] asm("_binary_www_app_js_start");
extern const uint8_t app_js_end[] asm("_binary_www_app_js_end");
extern const uint8_t style_css_start[] asm("_binary_www_style_css_start");
extern const uint8_t style_css_end[] asm("_binary_www_style_css_end");

static esp_err_t send_blob(httpd_req_t *req, const char *ctype, const uint8_t *start, const uint8_t *end)
{
    httpd_resp_set_type(req, ctype);
    return httpd_resp_send(req, (const char *)start, end - start);
}

static esp_err_t root_get(httpd_req_t *req)
{
    return send_blob(req, "text/html", index_html_start, index_html_end);
}

static esp_err_t app_js_get(httpd_req_t *req)
{
    return send_blob(req, "application/javascript", app_js_start, app_js_end);
}

static esp_err_t style_css_get(httpd_req_t *req)
{
    return send_blob(req, "text/css", style_css_start, style_css_end);
}

static esp_err_t send_json(httpd_req_t *req, const char *json)
{
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, json);
}

static esp_err_t wifi_scan_get(httpd_req_t *req)
{
    wifi_scan_hit_t hits[20];
    size_t count = 0;
    wifi_manager_scan(hits, 20, &count);
    cJSON *arr = cJSON_CreateArray();
    for (size_t i = 0; i < count; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "ssid", hits[i].ssid);
        cJSON_AddNumberToObject(o, "rssi", hits[i].rssi);
        cJSON_AddNumberToObject(o, "authmode", hits[i].authmode);
        cJSON_AddItemToArray(arr, o);
    }
    char *s = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    esp_err_t err = send_json(req, s ? s : "[]");
    if (s) {
        cJSON_free(s);
    }
    return err;
}

static esp_err_t read_body(httpd_req_t *req, char *buf, size_t buflen)
{
    int total = req->content_len;
    if (total <= 0 || (size_t)total >= buflen) {
        return ESP_ERR_INVALID_SIZE;
    }
    int received = 0;
    while (received < total) {
        int r = httpd_req_recv(req, buf + received, total - received);
        if (r <= 0) {
            return ESP_FAIL;
        }
        received += r;
    }
    buf[received] = '\0';
    return ESP_OK;
}

static esp_err_t wifi_connect_post(httpd_req_t *req)
{
    char body[192];
    if (read_body(req, body, sizeof(body)) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad body");
        return ESP_FAIL;
    }
    cJSON *root = cJSON_Parse(body);
    if (!root) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "json");
        return ESP_FAIL;
    }
    const cJSON *ssid = cJSON_GetObjectItem(root, "ssid");
    const cJSON *pass = cJSON_GetObjectItem(root, "password");
    if (!cJSON_IsString(ssid)) {
        cJSON_Delete(root);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "ssid required");
        return ESP_FAIL;
    }
    wifi_manager_start_sta(ssid->valuestring, cJSON_IsString(pass) ? pass->valuestring : "");
    cJSON_Delete(root);
    return send_json(req, "{\"ok\":true}");
}

static const char *wifi_state_str(wifi_ui_state_t s)
{
    switch (s) {
    case WIFI_UI_SCANNING:
        return "scanning";
    case WIFI_UI_CONNECTING:
        return "connecting";
    case WIFI_UI_GOT_IP:
        return "got_ip";
    case WIFI_UI_FAILED:
        return "failed";
    default:
        return "idle";
    }
}

static esp_err_t wifi_status_get(httpd_req_t *req)
{
    char ip[16] = {0};
    wifi_manager_get_sta_ip(ip, sizeof(ip));
    char json[256];
    snprintf(json, sizeof(json),
             "{\"state\":\"%s\",\"has_ip\":%s,\"ip\":\"%s\",\"error\":\"%s\"}",
             wifi_state_str(wifi_manager_get_ui_state()), wifi_manager_sta_has_ip() ? "true" : "false", ip,
             wifi_manager_get_last_error());
    return send_json(req, json);
}

static esp_err_t status_get(httpd_req_t *req)
{
    nvs_xyte_creds_t c;
    nvs_store_load_xyte(&c);
    nvs_wifi_creds_t w;
    nvs_store_load_wifi(&w);
    char ip[16] = {0};
    wifi_manager_get_sta_ip(ip, sizeof(ip));
    onboard_phase_t phase = nvs_store_get_onboard_phase();
    char json[768];
    snprintf(json, sizeof(json),
             "{"
             "\"onboard_phase\":%d,"
             "\"wifi\":{\"present\":%s,\"ssid\":\"%s\",\"state\":\"%s\",\"has_ip\":%s,\"ip\":\"%s\"},"
             "\"xyte\":{"
             "\"cloud_id\":\"%s\",\"sn\":\"%s\",\"registered\":%s,"
             "\"device_id\":\"%s\",\"hub_url\":\"%s\","
             "\"hardware_key_set\":%s,\"telemetry_interval_sec\":%d,"
             "\"last_http\":%d,\"last_ok\":%s,\"last_status\":\"%s\""
             "},"
             "\"agent_running\":%s"
             "}",
             (int)phase, w.present ? "true" : "false", w.ssid, wifi_state_str(wifi_manager_get_ui_state()),
             wifi_manager_sta_has_ip() ? "true" : "false", ip, c.cloud_id, c.sn, c.registered ? "true" : "false",
             c.device_id, c.hub_url,
             (c.hardware_key[0] && strcmp(c.hardware_key, "REPLACE_WITH_HARDWARE_KEY") != 0) ? "true" : "false",
             (int)c.telemetry_interval_sec, xyte_client_last_http_status(),
             xyte_client_last_ok() ? "true" : "false", xyte_client_last_status_text(),
             xyte_agent_is_running() ? "true" : "false");
    return send_json(req, json);
}

static esp_err_t xyte_config_get(httpd_req_t *req)
{
    nvs_xyte_creds_t c;
    nvs_store_load_xyte(&c);
    char json[512];
    snprintf(json, sizeof(json),
             "{\"cloud_id\":\"%s\",\"sn\":\"%s\",\"hardware_key\":\"%s\",\"telemetry_interval_sec\":%d,"
             "\"device_id\":\"%s\",\"hub_url\":\"%s\",\"registered\":%s}",
             c.cloud_id, c.sn, c.hardware_key, (int)c.telemetry_interval_sec, c.device_id, c.hub_url,
             c.registered ? "true" : "false");
    return send_json(req, json);
}

static esp_err_t xyte_config_put(httpd_req_t *req)
{
    char body[512];
    if (read_body(req, body, sizeof(body)) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "body");
        return ESP_FAIL;
    }
    cJSON *root = cJSON_Parse(body);
    if (!root) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "json");
        return ESP_FAIL;
    }
    nvs_xyte_creds_t c;
    nvs_store_load_xyte(&c);
    const cJSON *hk = cJSON_GetObjectItem(root, "hardware_key");
    const cJSON *sn = cJSON_GetObjectItem(root, "sn");
    const cJSON *iv = cJSON_GetObjectItem(root, "telemetry_interval_sec");
    if (cJSON_IsString(hk)) {
        strlcpy(c.hardware_key, hk->valuestring, sizeof(c.hardware_key));
    }
    if (cJSON_IsString(sn)) {
        strlcpy(c.sn, sn->valuestring, sizeof(c.sn));
    }
    if (cJSON_IsNumber(iv)) {
        c.telemetry_interval_sec = iv->valueint;
    }
    nvs_store_save_xyte(&c);
    cJSON_Delete(root);
    return send_json(req, "{\"ok\":true}");
}

static esp_err_t xyte_register_post(httpd_req_t *req)
{
    xyte_agent_request_register();
    nvs_xyte_creds_t c, out;
    nvs_store_load_xyte(&c);
    xyte_register_result_t r;
    esp_err_t err = xyte_client_register(&c, &out, &r);
    char json[192];
    snprintf(json, sizeof(json), "{\"ok\":%s,\"http\":%d,\"message\":\"%s\"}",
             err == ESP_OK ? "true" : "false", r.http_status, r.message[0] ? r.message : esp_err_to_name(err));
    if (err == ESP_OK) {
        nvs_store_set_onboard_phase(ONBOARD_GPIO);
    }
    return send_json(req, json);
}

static esp_err_t gpio_config_get(httpd_req_t *req)
{
    char buf[NVS_GPIO_CFG_MAX];
    gpio_map_get_config_json(buf, sizeof(buf));
    return send_json(req, buf);
}

static esp_err_t gpio_config_put(httpd_req_t *req)
{
    char body[NVS_GPIO_CFG_MAX];
    if (read_body(req, body, sizeof(body)) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "body");
        return ESP_FAIL;
    }
    esp_err_t err = gpio_map_apply_json(body);
    if (err == ESP_OK) {
        nvs_store_set_onboard_phase(ONBOARD_DONE);
    }
    char json[64];
    snprintf(json, sizeof(json), "{\"ok\":%s}", err == ESP_OK ? "true" : "false");
    return send_json(req, json);
}

static esp_err_t gpio_values_get(httpd_req_t *req)
{
    char buf[1024];
    gpio_map_values_json(buf, sizeof(buf));
    return send_json(req, buf);
}

static esp_err_t gpio_set_post(httpd_req_t *req)
{
    char body[128];
    if (read_body(req, body, sizeof(body)) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "body");
        return ESP_FAIL;
    }
    cJSON *root = cJSON_Parse(body);
    if (!root) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "json");
        return ESP_FAIL;
    }
    const cJSON *name = cJSON_GetObjectItem(root, "name");
    const cJSON *value = cJSON_GetObjectItem(root, "value");
    esp_err_t err = ESP_ERR_INVALID_ARG;
    if (cJSON_IsString(name) && cJSON_IsBool(value)) {
        err = gpio_map_set_output(name->valuestring, cJSON_IsTrue(value));
    }
    cJSON_Delete(root);
    char json[64];
    snprintf(json, sizeof(json), "{\"ok\":%s}", err == ESP_OK ? "true" : "false");
    return send_json(req, json);
}

static esp_err_t onboard_complete_wifi_post(httpd_req_t *req)
{
    if (wifi_manager_sta_has_ip()) {
        nvs_store_set_onboard_phase(ONBOARD_XYTE);
        return send_json(req, "{\"ok\":true}");
    }
    return send_json(req, "{\"ok\":false,\"error\":\"no_ip\"}");
}

esp_err_t web_ui_start(void)
{
    if (s_server) {
        return ESP_OK;
    }
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.uri_match_fn = httpd_uri_match_wildcard;
    config.max_uri_handlers = 20;
    config.stack_size = 8192;
    ESP_ERROR_CHECK(httpd_start(&s_server, &config));

    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = root_get},
        {.uri = "/app.js", .method = HTTP_GET, .handler = app_js_get},
        {.uri = "/style.css", .method = HTTP_GET, .handler = style_css_get},
        {.uri = "/api/wifi/scan", .method = HTTP_GET, .handler = wifi_scan_get},
        {.uri = "/api/wifi/connect", .method = HTTP_POST, .handler = wifi_connect_post},
        {.uri = "/api/wifi/status", .method = HTTP_GET, .handler = wifi_status_get},
        {.uri = "/api/wifi/complete", .method = HTTP_POST, .handler = onboard_complete_wifi_post},
        {.uri = "/api/status", .method = HTTP_GET, .handler = status_get},
        {.uri = "/api/xyte/config", .method = HTTP_GET, .handler = xyte_config_get},
        {.uri = "/api/xyte/config", .method = HTTP_PUT, .handler = xyte_config_put},
        {.uri = "/api/xyte/register", .method = HTTP_POST, .handler = xyte_register_post},
        {.uri = "/api/gpio/config", .method = HTTP_GET, .handler = gpio_config_get},
        {.uri = "/api/gpio/config", .method = HTTP_PUT, .handler = gpio_config_put},
        {.uri = "/api/gpio/values", .method = HTTP_GET, .handler = gpio_values_get},
        {.uri = "/api/gpio/set", .method = HTTP_POST, .handler = gpio_set_post},
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        httpd_register_uri_handler(s_server, &routes[i]);
    }
    ESP_LOGI(TAG, "HTTP UI started");
    return ESP_OK;
}
