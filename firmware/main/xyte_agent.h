#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t xyte_agent_start(void);
void xyte_agent_request_register(void);
bool xyte_agent_is_running(void);

#ifdef __cplusplus
}
#endif
