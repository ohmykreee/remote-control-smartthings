/** WebSocket client for the dsh-remote-control LAN protocol. */
#pragma once

#include <stdbool.h>
#include "esp_err.h"

esp_err_t dsh_client_start(void);
void dsh_client_stop(void);
bool dsh_client_is_connected(void);
bool dsh_client_started(void);

/** Send a media action: playpause / next / previous. */
esp_err_t dsh_client_send_action(const char *action);

/** Ask the host for a fresh snapshot set. */
esp_err_t dsh_client_refresh(void);

/** Force a reconnect (for example after the token changed). */
void dsh_client_restart(void);
