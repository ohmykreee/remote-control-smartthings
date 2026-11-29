#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "timekeeper.h"
#include "ui_icons.h"
#include "ui_ring.h"
#include "ui_theme.h"

static lv_obj_t *s_page;
static lv_obj_t *s_chip_icon;
static lv_obj_t *s_chip_temp;
static lv_obj_t *s_time;
static lv_obj_t *s_date;
static lv_obj_t *s_wifi;
static lv_obj_t *s_link_dot;
static lv_obj_t *s_batt_icon;
static lv_obj_t *s_batt;
static lv_obj_t *s_arc_a;

lv_obj_t *ui_clock_create(lv_obj_t *parent)
{
    s_page = ui_page_create(parent);

    s_arc_a = ui_ring_arc_rot(s_page, UI_RING_RADIUS, UI_RING_WIDTH, COL_ACCENT, 255, 270);
    ui_theme_track(s_arc_a, LV_STYLE_ARC_COLOR, LV_PART_INDICATOR, 0);

    lv_obj_t *chip = ui_icon_row(s_page, 5);
    lv_obj_align(chip, LV_ALIGN_CENTER, 0, -74);
    s_chip_icon = ui_image(chip, &ic_cloud_sun_s, 22, COL_AMBER, LV_OPA_COVER);
    s_chip_temp = ui_label(chip, F_D20, COL_TEXT_2, "--°");

    s_time = ui_label(s_page, F_D56, COL_TEXT, "--:--");
    lv_obj_align(s_time, LV_ALIGN_CENTER, 0, -22);

    s_date = ui_label(s_page, F_CJK13, COL_TEXT_2, "");
    lv_obj_align(s_date, LV_ALIGN_CENTER, 0, 20);

    lv_obj_t *row = ui_icon_row(s_page, 9);
    lv_obj_align(row, LV_ALIGN_CENTER, 0, 56);
    s_wifi = ui_image(row, &ic_wifi, 18, COL_TEXT_2, LV_OPA_COVER);
    s_link_dot = ui_ring_dot(row, 8, COL_OK);
    s_batt_icon = ui_image(row, &ic_battery, 22, COL_TEXT_2, LV_OPA_COVER);
    s_batt = ui_label(row, F_D12, COL_TEXT_2, "--");
    return s_page;
}

void ui_clock_update(const app_state_t *st)
{
    char buf[96];
    timekeeper_hm(buf, sizeof(buf));
    lv_label_set_text(s_time, buf);
    timekeeper_date(buf, sizeof(buf));
    lv_label_set_text(s_date, buf);

    if (st->wx_ok) {
        lv_obj_set_style_image_recolor(s_chip_icon, st->is_day ? COL_AMBER : COL_CYAN, 0);
        lv_image_set_src(s_chip_icon, ui_weather_icon_small(st->code, st->is_day));
        snprintf(buf, sizeof(buf), "%.0f°", st->temp);
        lv_label_set_text(s_chip_temp, buf);
    } else {
        lv_label_set_text(s_chip_temp, "--°");
    }

    struct tm tm;
    int sec = 0;
    if (timekeeper_local(&tm)) sec = tm.tm_sec;
    const int deg = sec * 6;

    ui_ring_arc_set(s_arc_a, 0, deg);

    if (st->ws_connected) {
        lv_image_set_src(s_wifi, ui_wifi_icon(st->rssi));
        lv_obj_set_style_image_recolor(s_wifi, COL_ACCENT, 0);
        lv_obj_set_style_bg_color(s_link_dot, COL_OK, 0);
    } else if (st->wifi_connected) {
        lv_image_set_src(s_wifi, ui_wifi_icon(st->rssi));
        lv_obj_set_style_image_recolor(s_wifi, COL_TEXT_2, 0);
        lv_obj_set_style_bg_color(s_link_dot, COL_WARN, 0);
    } else {
        lv_image_set_src(s_wifi, &ic_wifi_off);
        lv_obj_set_style_image_recolor(s_wifi, COL_TEXT_3, 0);
        lv_obj_set_style_bg_color(s_link_dot, COL_DANGER, 0);
    }

    if (st->batt_percent >= 0) {
        const bool low = st->batt_percent <= 20;
        lv_image_set_src(s_batt_icon, low ? &ic_battery_low : &ic_battery);
        lv_obj_set_style_image_recolor(s_batt_icon, low ? COL_DANGER : COL_TEXT_2, 0);
        lv_obj_set_style_text_color(s_batt, low ? COL_DANGER : COL_TEXT_2, 0);
        snprintf(buf, sizeof(buf), "%d", st->batt_percent);
        lv_label_set_text(s_batt, buf);
    } else {
        lv_label_set_text(s_batt, "--");
    }
}
