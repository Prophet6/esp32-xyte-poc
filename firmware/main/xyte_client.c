#include "xyte_client.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"

static const char *TAG = "xyte_client";
static char s_status_text[96];
static int s_http_status;
static bool s_last_ok;

const char *xyte_client_last_status_text(void)
{
    return s_status_text;
}

int xyte_client_last_http_status(void)
{
    return s_http_status;
}

bool xyte_client_last_ok(void)
{
    return s_last_ok;
}

esp_err_t xyte_client_init(void)
{
    strlcpy(s_status_text, "idle", sizeof(s_status_text));
    s_http_status = 0;
    s_last_ok = false;
    return ESP_OK;
}

typedef struct {
    char *buf;
    int len;
    int cap;
} resp_buf_t;

static esp_err_t http_event(esp_http_client_event_t *evt)
{
    if (evt->event_id == HTTP_EVENT_ON_DATA && evt->user_data) {
        resp_buf_t *rb = evt->user_data;
        if (rb->len + evt->data_len < rb->cap) {
            memcpy(rb->buf + rb->len, evt->data, evt->data_len);
            rb->len += evt->data_len;
            rb->buf[rb->len] = '\0';
        }
    }
    return ESP_OK;
}

esp_err_t xyte_client_register(const nvs_xyte_creds_t *in, nvs_xyte_creds_t *out, xyte_register_result_t *res)
{
    if (!in || !out) {
        return ESP_ERR_INVALID_ARG;
    }
    if (res) {
        memset(res, 0, sizeof(*res));
    }
    s_last_ok = false;

    cJSON *body = cJSON_CreateObject();
    cJSON_AddStringToObject(body, "hardware_key", in->hardware_key);
    cJSON_AddStringToObject(body, "cloud_id", in->cloud_id);
    cJSON_AddStringToObject(body, "sn", in->sn);
    cJSON_AddStringToObject(body, "firmware_version", CONFIG_XYTE_FIRMWARE_VERSION);
    cJSON_AddStringToObject(body, "name", "ESP32-S3 GPIO Bridge");
    char *payload = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    if (!payload) {
        return ESP_ERR_NO_MEM;
    }

    char resp[1024] = {0};
    resp_buf_t rb = {.buf = resp, .len = 0, .cap = sizeof(resp)};

    esp_http_client_config_t cfg = {
        .url = "https://entry.xyte.io/v1/devices",
        .method = HTTP_METHOD_POST,
        .timeout_ms = 15000,
        .event_handler = http_event,
        .user_data = &rb,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, payload, strlen(payload));
    esp_err_t err = esp_http_client_perform(client);
    s_http_status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    cJSON_free(payload);

    if (res) {
        res->http_status = s_http_status;
    }

    if (err != ESP_OK) {
        snprintf(s_status_text, sizeof(s_status_text), "register transport: %s", esp_err_to_name(err));
        if (res) {
            strlcpy(res->message, s_status_text, sizeof(res->message));
        }
        return err;
    }

    cJSON *root = cJSON_Parse(resp);
    if (!root) {
        strlcpy(s_status_text, "register: bad JSON", sizeof(s_status_text));
        if (res) {
            strlcpy(res->message, s_status_text, sizeof(res->message));
        }
        return ESP_FAIL;
    }

    const cJSON *id = cJSON_GetObjectItem(root, "id");
    const cJSON *key = cJSON_GetObjectItem(root, "access_key");
    const cJSON *hub = cJSON_GetObjectItem(root, "hub_url");
    if (cJSON_IsString(id) && cJSON_IsString(key) && cJSON_IsString(hub)) {
        *out = *in;
        strlcpy(out->device_id, id->valuestring, sizeof(out->device_id));
        strlcpy(out->access_key, key->valuestring, sizeof(out->access_key));
        strlcpy(out->hub_url, hub->valuestring, sizeof(out->hub_url));
        out->registered = true;
        nvs_store_save_xyte(out);
        s_last_ok = true;
        strlcpy(s_status_text, "registered", sizeof(s_status_text));
        if (res) {
            res->success = true;
            strlcpy(res->message, "ok", sizeof(res->message));
        }
        ESP_LOGI(TAG, "registered device_id=%s hub=%s", out->device_id, out->hub_url);
    } else {
        strlcpy(s_status_text, "register: missing fields", sizeof(s_status_text));
        if (res) {
            strlcpy(res->message, s_status_text, sizeof(res->message));
        }
        err = ESP_FAIL;
    }
    cJSON_Delete(root);
    return err;
}

esp_err_t xyte_client_send_telemetry(const nvs_xyte_creds_t *creds, const char *status,
                                     const char *telemetries_object_json, bool override,
                                     xyte_telemetry_result_t *res)
{
    if (!creds || !creds->registered) {
        return ESP_ERR_INVALID_STATE;
    }
    if (res) {
        memset(res, 0, sizeof(*res));
    }

    char url[256];
    snprintf(url, sizeof(url), "%s/v1/devices/%s/telemetry", creds->hub_url, creds->device_id);

    char body[1536];
    snprintf(body, sizeof(body),
             "{\"status\":\"%s\",\"override\":%s,\"telemetries\":{%s}}", status ? status : "online",
             override ? "true" : "false", telemetries_object_json ? telemetries_object_json : "");

    char resp[1024] = {0};
    resp_buf_t rb = {.buf = resp, .len = 0, .cap = sizeof(resp)};
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 15000,
        .event_handler = http_event,
        .user_data = &rb,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Authorization", creds->access_key);
    esp_http_client_set_post_field(client, body, strlen(body));
    esp_err_t err = esp_http_client_perform(client);
    s_http_status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (res) {
        res->http_status = s_http_status;
    }
    if (err != ESP_OK) {
        snprintf(s_status_text, sizeof(s_status_text), "telemetry transport: %s", esp_err_to_name(err));
        s_last_ok = false;
        return err;
    }

    cJSON *root = cJSON_Parse(resp);
    if (root) {
        if (res) {
            res->success = cJSON_IsTrue(cJSON_GetObjectItem(root, "success"));
            res->command_pending = cJSON_IsTrue(cJSON_GetObjectItem(root, "command"));
            const cJSON *cv = cJSON_GetObjectItem(root, "config_version");
            const cJSON *sd = cJSON_GetObjectItem(root, "space_data_version");
            if (cJSON_IsNumber(cv)) {
                res->config_version = cv->valueint;
            }
            if (cJSON_IsNumber(sd)) {
                res->space_data_version = sd->valueint;
            }
            res->success = res->success || (s_http_status >= 200 && s_http_status < 300);
        }
        s_last_ok = s_http_status >= 200 && s_http_status < 300;
        strlcpy(s_status_text, s_last_ok ? "telemetry ok" : "telemetry rejected", sizeof(s_status_text));
        cJSON_Delete(root);
    } else {
        s_last_ok = s_http_status >= 200 && s_http_status < 300;
        strlcpy(s_status_text, s_last_ok ? "telemetry ok (no body)" : "telemetry error", sizeof(s_status_text));
    }
    return s_last_ok ? ESP_OK : ESP_FAIL;
}
