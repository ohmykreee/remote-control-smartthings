#include "ui.h"

#include <stdio.h>
#include <string.h>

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
static lv_obj_t *s_temp_arc;
static lv_obj_t *s_hum_arc;

/* the two half rings leave the top / bottom of the circle to the page, the way
 * the performance quadrants leave their four cardinal gaps */
#define RING_HALF_SPAN 160
#define TEMP_START_DEG 190 /* 10 deg above 9 o'clock, clockwise over the top */
#define HUM_START_DEG 170  /* 10 deg below 9 o'clock, counter-clockwise under */

/* what the arcs currently show, so a poll that changes nothing costs nothing */
static lv_color_t s_temp_colour;
static lv_color_t s_hum_colour;
static int s_temp_span = -1;
static int s_hum_span = -1;

/* ---- value colour ramps: the ring itself is a scale, so it needs no theme ---- */

typedef struct {
    float at;
    uint32_t rgb;
} colour_stop_t;

static lv_color_t ramp(const colour_stop_t *stops, int count, float value)
{
    if (value <= stops[0].at) return lv_color_hex(stops[0].rgb);
    for (int i = 1; i < count; i++) {
        if (value <= stops[i].at) {
            const float span = stops[i].at - stops[i - 1].at;
            const float t = span > 0 ? (value - stops[i - 1].at) / span : 1.0f;
            return lv_color_mix(lv_color_hex(stops[i].rgb), lv_color_hex(stops[i - 1].rgb), (uint8_t)(t * 255.0f));
        }
    }
    return lv_color_hex(stops[count - 1].rgb);
}

#define TEMP_SCALE_MIN (-10.0f)
#define TEMP_SCALE_MAX 40.0f

static const colour_stop_t kTempStops[] = {
    {-10, 0x4C8DFF}, /* deep cold */
    {0, 0x38BDF8},
    {8, 0x2DD4BF},
    {16, 0x34D399},  /* comfortable */
    {22, 0xFBBF24},
    {30, 0xFB923C},
    {38, 0xEF4444}, /* hot */
};

static const colour_stop_t kHumStops[] = {
    {0, 0xF59E0B}, /* dry */
    {30, 0x34D399},
    {55, 0x22D3EE},
    {80, 0x38BDF8},
    {100, 0x6366F1}, /* soaked */
};

static lv_color_t temp_colour(float value)
{
    return ramp(kTempStops, (int)(sizeof(kTempStops) / sizeof(kTempStops[0])), value);
}

static lv_color_t hum_colour(float value)
{
    return ramp(kHumStops, (int)(sizeof(kHumStops) / sizeof(kHumStops[0])), value);
}

/** Fraction of the free half circle: 0..RING_HALF_SPAN degrees. */
static int half_span(float value, float low, float high)
{
    float p = (value - low) / (high - low);
    if (p < 0) p = 0;
    if (p > 1) p = 1;
    return (int)(p * (float)RING_HALF_SPAN + 0.5f);
}

/** One solid arc, hidden while it has no length (a rounded cap would show). */
static void ring_apply(lv_obj_t *arc, int start_deg, int span_deg, lv_color_t colour)
{
    if (span_deg <= 0) {
        lv_obj_add_flag(arc, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_arc_color(arc, colour, LV_PART_INDICATOR);
    ui_ring_arc_set(arc, start_deg, start_deg + span_deg);
}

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

    /* Two solid half-circle gauges: temperature runs clockwise over the top
     * from 9 o'clock, humidity counter-clockwise under the bottom. Each one
     * keeps a 10 degree gap from the 3 / 9 o'clock line, so the halves stay
     * visibly apart like the performance quadrants. */
    s_temp_arc = ui_ring_arc(s_page, UI_RING_RADIUS, UI_RING_WIDTH, COL_AMBER, 255);
    s_hum_arc = ui_ring_arc(s_page, UI_RING_RADIUS, UI_RING_WIDTH, COL_CYAN, 255);
    ui_ring_arc_set(s_temp_arc, 0, 0);
    ui_ring_arc_set(s_hum_arc, 0, 0);
    lv_obj_add_flag(s_temp_arc, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_hum_arc, LV_OBJ_FLAG_HIDDEN);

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

void ui_weather_update(const app_state_t *st)
{
    char buf[96];
    if (!st->wx_ok) {
        ui_label_set(s_city, "天气");
        ui_label_set(s_temp, "--°");
        ui_label_set(s_hum, "--");
        ui_label_set(s_high, "--");
        ui_label_set(s_low, "--");
        lv_obj_add_flag(s_temp_arc, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_hum_arc, LV_OBJ_FLAG_HIDDEN);
        s_temp_span = -1;
        s_hum_span = -1;
        return;
    }

    ui_ellipsize(buf, sizeof(buf), st->city[0] ? st->city : "位置", F_CJK15, 150);
    ui_label_set(s_city, buf);

    lv_image_set_src(s_icon, ui_weather_icon(st->code, st->is_day));
    lv_obj_set_style_image_recolor(s_icon, st->is_day ? COL_AMBER : COL_CYAN, 0);

    snprintf(buf, sizeof(buf), "%.0f°", st->temp);
    ui_label_set(s_temp, buf);
    snprintf(buf, sizeof(buf), "%.0f%%", st->humidity);
    ui_label_set(s_hum, buf);
    snprintf(buf, sizeof(buf), "%.0f°", st->high);
    ui_label_set(s_high, buf);
    snprintf(buf, sizeof(buf), "%.0f°", st->low);
    ui_label_set(s_low, buf);

    /* upper half: temperature, coloured by the value itself (cold blue to hot
     * red), filled clockwise from the left */
    const int tspan = half_span(st->temp, TEMP_SCALE_MIN, TEMP_SCALE_MAX);
    const lv_color_t tcol = temp_colour(st->temp);
    if (tspan != s_temp_span || !lv_color_eq(tcol, s_temp_colour)) {
        s_temp_span = tspan;
        s_temp_colour = tcol;
        ring_apply(s_temp_arc, TEMP_START_DEG, tspan, tcol);
    }

    /* lower half: humidity, coloured by the value (dry amber to soaked indigo),
     * filled counter-clockwise from the left */
    const int hspan = half_span(st->humidity, 0.0f, 100.0f);
    const lv_color_t hcol = hum_colour(st->humidity);
    if (hspan != s_hum_span || !lv_color_eq(hcol, s_hum_colour)) {
        s_hum_span = hspan;
        s_hum_colour = hcol;
        ring_apply(s_hum_arc, HUM_START_DEG - hspan, hspan, hcol);
    }
}
