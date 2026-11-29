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
static lv_obj_t *s_arc_a;

/* what the page already shows: the timer runs four times a second and must not
 * re-invalidate widgets whose value did not move */
static const void *s_wifi_src;
static const void *s_chip_src;
static int s_wifi_state = -1;
static int s_sec_shown = -1;
static int s_batt_state = -2; /* -2 = not drawn yet, -1 unknown, 0 ok, 1 low */
static int s_chip_day_shown = -1;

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
    /* no percentage next to it: the icon alone carries the state */
    s_batt_icon = ui_image(row, &ic_battery, 22, COL_TEXT_2, LV_OPA_COVER);
    return s_page;
}

void ui_clock_update(const app_state_t *st)
{
    char buf[96];
    timekeeper_hm(buf, sizeof(buf));
    ui_label_set(s_time, buf);
    timekeeper_date(buf, sizeof(buf));
    ui_label_set(s_date, buf);

    if (st->wx_ok) {
        if ((int)st->is_day != s_chip_day_shown) {
            s_chip_day_shown = st->is_day;
            lv_obj_set_style_image_recolor(s_chip_icon, st->is_day ? COL_AMBER : COL_CYAN, 0);
        }
        const void *chip_src = ui_weather_icon_small(st->code, st->is_day);
        if (chip_src != s_chip_src) {
            s_chip_src = chip_src;
            lv_image_set_src(s_chip_icon, chip_src);
        }
        snprintf(buf, sizeof(buf), "%.0f°", st->temp);
        ui_label_set(s_chip_temp, buf);
    } else {
        ui_label_set(s_chip_temp, "--°");
    }

    struct tm tm;
    int sec = 0;
    if (timekeeper_local(&tm)) sec = tm.tm_sec;
    if (sec != s_sec_shown) {
        s_sec_shown = sec;
        const int deg = sec * 6;
        if (deg == 0) {
            /* a zero-length rounded arc would leave a dot at 12 o'clock */
            lv_obj_add_flag(s_arc_a, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(s_arc_a, LV_OBJ_FLAG_HIDDEN);
            ui_ring_arc_set(s_arc_a, 0, deg);
        }
    }

    const int wifi_state = st->ws_connected ? 0 : (st->wifi_connected ? 1 : 2);
    const void *wifi_src = (st->ws_connected || st->wifi_connected) ? ui_wifi_icon(st->rssi) : &ic_wifi_off;
    if (wifi_state != s_wifi_state || wifi_src != s_wifi_src) {
        s_wifi_state = wifi_state;
        s_wifi_src = wifi_src;
        lv_image_set_src(s_wifi, wifi_src);
        const lv_color_t icon = wifi_state == 0 ? COL_ACCENT : (wifi_state == 1 ? COL_TEXT_2 : COL_TEXT_3);
        const lv_color_t dot = wifi_state == 0 ? COL_OK : (wifi_state == 1 ? COL_WARN : COL_DANGER);
        lv_obj_set_style_image_recolor(s_wifi, icon, 0);
        lv_obj_set_style_bg_color(s_link_dot, dot, 0);
    }

    const int batt_state = st->batt_percent < 0 ? -1 : (st->batt_percent <= 20 ? 1 : 0);
    if (batt_state != s_batt_state) {
        s_batt_state = batt_state;
        lv_image_set_src(s_batt_icon, batt_state == 1 ? &ic_battery_low : &ic_battery);
        const lv_color_t color = batt_state == 1 ? COL_DANGER : (batt_state == 0 ? COL_TEXT_2 : COL_TEXT_3);
        lv_obj_set_style_image_recolor(s_batt_icon, color, 0);
    }
}
