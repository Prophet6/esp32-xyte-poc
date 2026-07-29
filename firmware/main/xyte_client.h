#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "nvs_store.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool success;
    bool command_pending;
    int config_version;
    int space_data_version;
    int http_status;
    char message[96];
} xyte_telemetry_result_t;

typedef struct {
    bool success;
    int http_status;
    char message[96];
} xyte_register_result_t;

esp_err_t xyte_client_init(void);
esp_err_t xyte_client_register(const nvs_xyte_creds_t *in, nvs_xyte_creds_t *out, xyte_register_result_t *res);
esp_err_t xyte_client_send_telemetry(const nvs_xyte_creds_t *creds, const char *status,
                                     const char *telemetries_object_json, bool override,
                                     xyte_telemetry_result_t *res);

const char *xyte_client_last_status_text(void);
int xyte_client_last_http_status(void);
bool xyte_client_last_ok(void);

#ifdef __cplusplus
}
#endif
