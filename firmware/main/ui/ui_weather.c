#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "timekeeper.h"
#include "ui_icons.h"
#include "ui_ring.h"
#include "ui_theme.h"
#include "util.h"

static lv_obj_t *s_page;
static lv_obj_t *s_city;
static lv_obj_t *s_icon;
static lv_obj_t *s_temp;
static lv_obj_t *s_hum;
static lv_obj_t *s_high;
static lv_obj_t *s_low;
static ui_ring_gradient_t s_daylight;

const char *ui_weather_text(int code)
{
    switch (code) {
    case 0: return "晴";
    case 1: return "少云";
    case 2: return "多云";
    case 3: return "阴";
    case 45:
    case 48: return "雾";
    case 51:
    case 53:
    case 55:
    case 56:
    case 57:
    case 61: return "小雨";
    case 63: return "中雨";
    case 65: return "大雨";
    case 66:
    case 67: return "冻雨";
    case 71: return "小雪";
    case 73: return "中雪";
    case 75: return "大雪";
    case 77: return "雪粒";
    case 80: return "阵雨";
    case 81: return "强阵雨";
    case 82: return "暴雨";
    case 85: return "阵雪";
    case 86: return "强阵雪";
    case 95:
    case 96: return "雷雨";
    case 99: return "雷暴";
    default: return "未知";
    }
}

const void *ui_weather_icon(int code, bool is_day)
{
    switch (code) {
    case 0:
    case 1:
        return is_day ? (const void *)&ic_sun : (const void *)&ic_moon;
    case 2:
        return is_day ? (const void *)&ic_cloud_sun : (const void *)&ic_moon;
    case 3:
        return &ic_cloud;
    case 45:
    case 48:
        return &ic_fog;
    case 51:
    case 53:
    case 55:
    case 56:
    case 57:
    case 61:
    case 63:
    case 65:
    case 66:
    case 67:
    case 80:
    case 81:
        return &ic_rain;
    case 71:
    case 73:
    case 75:
    case 77:
    case 85:
    case 86:
        return &ic_snow;
    case 82:
    case 95:
    case 96:
    case 99:
        return &ic_storm;
    default:
        return is_day ? (const void *)&ic_cloud_sun : (const void *)&ic_moon;
    }
}

const void *ui_weather_icon_small(int code, bool is_day)
{
    switch (code) {
    case 0:
    case 1:
        return is_day ? (const void *)&ic_sun_s : (const void *)&ic_moon_s;
    case 2:
        return is_day ? (const void *)&ic_cloud_sun_s : (const void *)&ic_moon_s;
    case 3:
        return &ic_cloud_s;
    case 45:
    case 48:
        return &ic_fog_s;
    case 51:
    case 53:
    case 55:
    case 56:
    case 57:
    case 61:
    case 63:
    case 65:
    case 66:
    case 67:
    case 80:
    case 81:
        return &ic_rain_s;
    case 71:
    case 73:
    case 75:
    case 77:
    case 85:
    case 86:
        return &ic_snow_s;
    case 82:
    case 95:
    case 96:
    case 99:
        return &ic_storm_s;
    default:
        return is_day ? (const void *)&ic_cloud_sun_s : (const void *)&ic_moon_s;
    }
}

lv_obj_t *ui_weather_create(lv_obj_t *parent)
{
    s_page = ui_page_create(parent);

    ui_ring_gradient_create(&s_daylight, s_page, 20, COL_AMBER, COL_ORANGE, 0);

    s_city = ui_label(s_page, F_CJK15, COL_TEXT, "天气");
    lv_obj_align(s_city, LV_ALIGN_CENTER, 0, -76);

    s_icon = ui_image(s_page, &ic_cloud_sun, 48, COL_AMBER, LV_OPA_COVER);
    lv_obj_align(s_icon, LV_ALIGN_CENTER, 0, -32);

    s_temp = ui_label(s_page, F_D40, COL_TEXT, "--°");
    lv_obj_align(s_temp, LV_ALIGN_CENTER, 0, 16);

    lv_obj_t *row = ui_icon_row(s_page, 18);
    lv_obj_align(row, LV_ALIGN_CENTER, 0, 58);

    lv_obj_t *hum = ui_icon_row(row, 4);
    ui_image(hum, &ic_droplet, 16, COL_CYAN, LV_OPA_COVER);
    s_hum = ui_label(hum, F_D16, COL_TEXT_2, "--");

    lv_obj_t *hi = ui_icon_row(row, 3);
    ui_image(hi, &ic_up, 12, COL_ORANGE, LV_OPA_COVER);
    s_high = ui_label(hi, F_D16, COL_TEXT_2, "--");

    lv_obj_t *lo = ui_icon_row(row, 3);
    ui_image(lo, &ic_down, 12, COL_CYAN, LV_OPA_COVER);
    s_low = ui_label(lo, F_D16, COL_TEXT_2, "--");
    return s_page;
}

static int hm_to_min(const char *text)
{
    int h = 0, m = 0;
    if (!text || sscanf(text, "%d:%d", &h, &m) != 2) return -1;
    return h * 60 + m;
}

void ui_weather_update(const app_state_t *st)
{
    char buf[96];
    if (!st->wx_ok) {
        lv_label_set_text(s_city, "天气");
        lv_label_set_text(s_temp, "--°");
        lv_label_set_text(s_hum, "--");
        lv_label_set_text(s_high, "--");
        lv_label_set_text(s_low, "--");
        ui_ring_gradient_set(&s_daylight, 180, 180);
        return;
    }

    ui_ellipsize(buf, sizeof(buf), st->city[0] ? st->city : "位置", F_CJK15, 150);
    lv_label_set_text(s_city, buf);

    lv_image_set_src(s_icon, ui_weather_icon(st->code, st->is_day));
    lv_obj_set_style_image_recolor(s_icon, st->is_day ? COL_AMBER : COL_CYAN, 0);

    snprintf(buf, sizeof(buf), "%.0f°", st->temp);
    lv_label_set_text(s_temp, buf);
    snprintf(buf, sizeof(buf), "%.0f%%", st->humidity);
    lv_label_set_text(s_hum, buf);
    snprintf(buf, sizeof(buf), "%.0f°", st->high);
    lv_label_set_text(s_high, buf);
    snprintf(buf, sizeof(buf), "%.0f°", st->low);
    lv_label_set_text(s_low, buf);

    const int rise = hm_to_min(st->sunrise);
    const int set = hm_to_min(st->sunset);
    int now_min = -1;
    struct tm tm;
    if (timekeeper_local(&tm)) now_min = tm.tm_hour * 60 + tm.tm_min;

    int end = 180;
    if (rise >= 0 && set > rise && now_min >= 0) {
        float p = (float)(now_min - rise) / (float)(set - rise);
        if (p < 0) p = 0;
        if (p > 1) p = 1;
        end = 180 + (int)(180.0f * p);
    }
    ui_ring_gradient_set(&s_daylight, 180, end);
}
