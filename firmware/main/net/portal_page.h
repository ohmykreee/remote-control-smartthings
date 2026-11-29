/** The settings page and the JSON endpoints behind it. */
#pragma once

#include "esp_http_server.h"

void portal_send_index(httpd_req_t *req);

/** Networks the radio can hear, as JSON: [{"s":"ssid","r":-63}, ...] */
void portal_send_scan(httpd_req_t *req);
