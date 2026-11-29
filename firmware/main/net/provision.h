/**
 * First-run setup: pick a network on the device, then configure the host from
 * a phone on that same network.
 *
 * The board never runs its own access point in normal use, so the screen has
 * to carry the whole Wi-Fi conversation: a scan, a list, a keyboard for the
 * passphrase, and the address to open once it has an address. This module owns
 * that state machine; ui/ui_setup.c draws it, and its widgets call back here.
 *
 * All calls are safe from any task. The UI polls provision_view() and redraws
 * when the revision changes.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_wifi_types.h"

#define PROV_MAX_APS 16

typedef enum {
    PROV_IDLE = 0,   /**< running normally; the five pages are on screen */
    PROV_SCANNING,   /**< the radio is looking for networks */
    PROV_LIST,       /**< networks on screen, waiting for a tap */
    PROV_KEYBOARD,   /**< the passphrase of the chosen network */
    PROV_CONNECTING, /**< joining */
    PROV_FAILED,     /**< the join failed; retry or choose another network */
    PROV_ONLINE,     /**< joined; the screen shows where to configure the host */
} prov_phase_t;

typedef struct {
    prov_phase_t phase;
    uint32_t revision;
    int count;
    char target[33];      /**< SSID being joined or configured */
    bool target_secure;
    bool retry_ok;        /**< the failure came from a join, so "retry" means something */
    char error[72];
    char ip[20];
    char url[40];         /**< http://<ip> */
    char ssid[33];        /**< the network we are on, if any */
} prov_view_t;

void provision_init(void);

/** Boot decision: join what is stored, or open the picker. */
void provision_start(void);

/** Pump the state machine; call from the main loop every few hundred ms. */
void provision_tick(void);

/** Show the picker (long press, console). */
void provision_open(void);

/** Scan again from the list. */
void provision_rescan(void);

/**
 * Bring up our own access point and show the address page instead of joining a
 * network: the way in when the router cannot be reached (metal case, no
 * credentials yet). The page also hosts the switch that turns it off again.
 */
void provision_portal_open(void);

/** A row was tapped; returns true when a passphrase is needed. */
bool provision_select(int index);

/** The keyboard was submitted. */
void provision_submit(const char *passphrase);

/** Retry the network that failed. */
void provision_retry(void);

/** Keyboard or failure screen back to the list. */
void provision_cancel(void);

/** Leave provisioning for the main pages. */
void provision_close(void);

/** The current phase, without copying the rest of the view. */
prov_phase_t provision_phase(void);

const wifi_ap_record_t *provision_ap(int index);
void provision_view(prov_view_t *out);
