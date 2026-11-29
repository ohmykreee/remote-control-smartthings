/**
 * The "open this address from a phone" panel.
 *
 * One panel serves two places: the online step of the setup flow and the QR
 * page of the pull-down shade, so the link, the QR code and the temporary
 * access point switch look and behave the same wherever they show up.
 */
#pragma once

#include <stdbool.h>

#include "lvgl.h"

/** Vertical layout of one panel, in screen coordinates relative to the centre. */
typedef struct {
    int title_y;  /**< status row: tick / wifi-off plus "已连接" or "临时热点" */
    int ip_y;
    int qr_y;
    int qr_size;
    int hint_y;
    int switch_y;
    int link_y;
    /** Tapped on "换 Wi-Fi": reopen the picker (may be NULL). */
    void (*wifi_cb)(void);
} ui_config_layout_t;

typedef struct {
    ui_config_layout_t layout;
    lv_obj_t *head_icon;
    lv_obj_t *title;
    lv_obj_t *ip;
    lv_obj_t *qr;
    lv_obj_t *hint;
    lv_obj_t *sw;
    lv_obj_t *sw_label;
    lv_obj_t *link;
    char url[48];
    uint8_t state; /**< access point / station bits the last refresh drew */
    lv_color_t accent_seen;
    bool updating;
} ui_config_t;

/** Build the panel inside `parent` (a page or a screen). */
void ui_config_build(ui_config_t *cfg, lv_obj_t *parent, const ui_config_layout_t *layout);

/** Re-read the link state: address, QR payload and access point switch. */
void ui_config_refresh(ui_config_t *cfg);
