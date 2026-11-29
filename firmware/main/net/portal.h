/**
 * Settings page, served on the network the board joined.
 *
 * There is no access point any more: Wi-Fi is configured on the panel, so the
 * page only has to carry what is awkward to type on a 240 px circle -- the DSH
 * host, its port and token, and the TLS choices.
 */
#pragma once

#include <stdbool.h>
#include "esp_err.h"

esp_err_t portal_start(void);
void portal_stop(void);
bool portal_running(void);

#define PORTAL_PORT 80
