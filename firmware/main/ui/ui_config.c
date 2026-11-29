#include "ui_config.h"

#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "ui_icons.h"
#include "ui_theme.h"
#include "wifi_manager.h"

static void ap_switch_cb(lv_event_t *e)
{
    ui_config_t *cfg = (ui_config_t *)lv_event_get_user_data(e);
    if (!cfg || cfg->updating) return;
    lv_obj_t *sw = lv_event_get_target(e);
    if (lv_obj_has_state(sw, LV_STATE_CHECKED)) {
        wifi_manager_start_ap();
    } else {
        wifi_manager_stop_ap();
    }
    cfg->url[0] = '\0'; /* redraw the QR and the address right away */
    ui_config_refresh(cfg);
}

static void wifi_link_cb(lv_event_t *e)
{
    ui_config_t *cfg = (ui_config_t *)lv_event_get_user_data(e);
    if (cfg && cfg->layout.wifi_cb) cfg->layout.wifi_cb();
}

void ui_config_build(ui_config_t *cfg, lv_obj_t *parent, const ui_config_layout_t *layout)
{
    if (!cfg || !parent || !layout) return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->layout = *layout;

    cfg->head_icon = ui_image(parent, &ic_check, 18, ui_accent(), LV_OPA_COVER);
    lv_obj_align(cfg->head_icon, LV_ALIGN_CENTER, -34, layout->title_y);
    cfg->title = ui_label(parent, F_CJK13, ui_accent(), "已连接");
    lv_obj_align(cfg->title, LV_ALIGN_CENTER, 12, layout->title_y);

    cfg->ip = ui_label(parent, F_D20, COL_TEXT, "");
    lv_obj_set_width(cfg->ip, 196);
    lv_obj_set_style_text_align(cfg->ip, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(cfg->ip, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(cfg->ip, LV_ALIGN_CENTER, 0, layout->ip_y);

    cfg->qr = lv_qrcode_create(parent);
    lv_qrcode_set_size(cfg->qr, layout->qr_size);
    lv_qrcode_set_dark_color(cfg->qr, COL_TEXT);
    lv_qrcode_set_light_color(cfg->qr, COL_BG);
    lv_obj_align(cfg->qr, LV_ALIGN_CENTER, 0, layout->qr_y);

    cfg->hint = ui_label(parent, F_CJK13, COL_TEXT_2, "手机浏览器打开");
    lv_obj_align(cfg->hint, LV_ALIGN_CENTER, 0, layout->hint_y);

    /* temporary access point: the switch, its name beside it */
    cfg->sw = lv_switch_create(parent);
    lv_obj_set_size(cfg->sw, 40, 20);
    lv_obj_align(cfg->sw, LV_ALIGN_CENTER, 26, layout->switch_y);
    lv_obj_set_style_bg_color(cfg->sw, lv_color_hex(0x1B2D2A), LV_PART_MAIN);
    lv_obj_set_style_bg_color(cfg->sw, ui_accent(), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(cfg->sw, COL_TEXT, LV_PART_KNOB);
    lv_obj_add_event_cb(cfg->sw, ap_switch_cb, LV_EVENT_VALUE_CHANGED, cfg);

    cfg->sw_label = ui_label(parent, F_CJK13, COL_TEXT_2, "临时热点");
    lv_obj_align(cfg->sw_label, LV_ALIGN_CENTER, -34, layout->switch_y);

    /* a button rather than a dim text link: it is the way back to the picker */
    cfg->link = lv_obj_create(parent);
    lv_obj_remove_style_all(cfg->link);
    lv_obj_set_size(cfg->link, 104, 28);
    lv_obj_add_flag(cfg->link, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(cfg->link, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(cfg->link, lv_color_hex(0x0C1A18), 0);
    lv_obj_set_style_bg_opa(cfg->link, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(cfg->link, COL_ACCENT_D, LV_STATE_PRESSED);
    lv_obj_set_style_border_color(cfg->link, lv_color_hex(0x1C3B36), 0);
    lv_obj_set_style_border_width(cfg->link, 1, 0);
    lv_obj_align(cfg->link, LV_ALIGN_CENTER, 0, layout->link_y);
    lv_obj_add_event_cb(cfg->link, wifi_link_cb, LV_EVENT_CLICKED, cfg);
    lv_obj_t *link_row = ui_icon_row(cfg->link, 5);
    ui_image(link_row, &ic_wifi, 16, COL_TEXT_2, LV_OPA_COVER);
    ui_label(link_row, F_CJK13, COL_TEXT_2, "换 Wi-Fi");
    lv_obj_center(link_row);
}

void ui_config_refresh(ui_config_t *cfg)
{
    if (!cfg || !cfg->qr) return;

    const bool ap = wifi_manager_ap_active();
    const bool sta = wifi_manager_sta_connected();
    const bool connected = sta || ap;
    const lv_color_t accent = ui_accent();

    char url[48];
    if (ap) {
        snprintf(url, sizeof(url), "http://192.168.4.1");
    } else if (sta) {
        snprintf(url, sizeof(url), "http://%s", wifi_manager_ip());
    } else {
        snprintf(url, sizeof(url), "http://192.168.4.1");
    }

    /* polled every 250 ms: only touch the widgets when something moved */
    const uint8_t state = (uint8_t)((ap ? 2 : 0) | (sta ? 1 : 0));
    if (state == cfg->state && strcmp(url, cfg->url) == 0 && lv_color_eq(accent, cfg->accent_seen)) return;
    cfg->state = state;
    cfg->accent_seen = accent;

    lv_label_set_text(cfg->title, ap ? "临时热点" : (sta ? "已连接" : "未联网"));
    lv_obj_set_style_text_color(cfg->title, ap ? COL_AMBER : (sta ? accent : COL_WARN), 0);
    lv_obj_set_style_image_recolor(cfg->head_icon, ap ? COL_AMBER : (sta ? accent : COL_WARN), 0);
    lv_image_set_src(cfg->head_icon, connected ? &ic_check : &ic_wifi_off);

    if (ap) {
        lv_obj_set_style_text_font(cfg->ip, F_D16, 0);
        lv_label_set_text(cfg->ip, wifi_manager_ap_ssid());
    } else {
        lv_obj_set_style_text_font(cfg->ip, F_D20, 0);
        lv_label_set_text(cfg->ip, sta ? wifi_manager_ip() : "--");
    }
    lv_label_set_text(cfg->sw_label, ap ? "热点已开" : "临时热点");

    if (strcmp(url, cfg->url) != 0) {
        snprintf(cfg->url, sizeof(cfg->url), "%s", url);
        lv_qrcode_update(cfg->qr, cfg->url, (uint32_t)strlen(cfg->url));
    }

    cfg->updating = true;
    if (ap) lv_obj_add_state(cfg->sw, LV_STATE_CHECKED);
    else lv_obj_clear_state(cfg->sw, LV_STATE_CHECKED);
    cfg->updating = false;
}
