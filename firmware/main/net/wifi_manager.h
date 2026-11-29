/**
 * Wi-Fi station: join, scan and link state.
 *
 * The board joins a network the user picks on its own screen (see
 * net/provision.c), so the station is the only mode in normal use: credentials
 * come from the screen, never from an access point of our own. The AP helpers
 * below remain for the serial console, which uses them to prove that the radio
 * really does start one -- useful on a board whose transmitter is suspect.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_wifi_types.h"

typedef enum {
    WIFI_LINK_IDLE = 0,   /* nothing configured, nothing happening */
    WIFI_LINK_CONNECTING, /* joining, or waiting to retry */
    WIFI_LINK_CONNECTED,  /* associated and holding an address */
    WIFI_LINK_FAILED,     /* gave up; the user has to choose again */
} wifi_link_state_t;

void wifi_manager_init(void);

/** Join the stored network, if there is one. */
void wifi_manager_start(void);

/**
 * Store the credentials and join. Returns immediately; watch
 * wifi_manager_link_state() (and wifi_manager_last_error()) for the outcome.
 * Passing NULL for pass joins an open network.
 */
void wifi_manager_join(const char *ssid, const char *pass);

/** Forget the stored network and stop trying. */
void wifi_manager_forget(void);

/** Drop the link but keep the credentials (the caller reconnects). */
void wifi_manager_disconnect(void);

/**
 * Scan, strongest first, one entry per SSID. Blocking (about two seconds);
 * call it from a worker task, not from the UI. Returns the number of records
 * written to out, or 0.
 */
uint16_t wifi_manager_scan(wifi_ap_record_t *out, uint16_t max);

wifi_link_state_t wifi_manager_link_state(void);
bool wifi_manager_sta_connected(void);
const char *wifi_manager_ip(void);
int wifi_manager_rssi(void);
const char *wifi_manager_ssid(void);
const char *wifi_manager_last_error(void);
int wifi_manager_disconnect_reason(void);

/** Pause automatic reconnection while something else owns the radio. */
void wifi_manager_set_scanning(bool scanning);
void wifi_manager_debug_info(void);

/* ---- access point, for the serial console only ---- */

esp_err_t wifi_manager_start_ap(void);
void wifi_manager_stop_ap(void);
bool wifi_manager_ap_active(void);
const char *wifi_manager_ap_ssid(void);
