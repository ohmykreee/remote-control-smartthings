#include "ui_theme.h"

#include <stdio.h>
#include <math.h>
#include <string.h>

#include "ui_icons.h"
#include "util.h"

/* ---------------- runtime accent palette ---------------- */

#define THEME_MAX_TRACKED 48

typedef struct {
    lv_obj_t *obj;
    lv_style_prop_t prop;
    lv_part_t part;
    int slot;
} theme_entry_t;

static theme_entry_t s_entries[THEME_MAX_TRACKED];
static int s_entry_count;
static lv_color_t s_accent;
static lv_color_t s_accent2;
static lv_color_t s_dim;
static lv_color_t s_dim2;

static void rgb_to_hsv(uint32_t rgb, float *h, float *s, float *v)
{
    const float r = (float)((rgb >> 16) & 0xFF) / 255.0f;
    const float g = (float)((rgb >> 8) & 0xFF) / 255.0f;
    const float b = (float)(rgb & 0xFF) / 255.0f;
    const float max = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const float min = r < g ? (r < b ? r : b) : (g < b ? g : b);
    const float d = max - min;
    float hh = 0;
    if (d > 0.0001f) {
        if (max == r) hh = 60.0f * ((g - b) / d);
        else if (max == g) hh = 60.0f * (2.0f + (b - r) / d);
        else hh = 60.0f * (4.0f + (r - g) / d);
    }
    if (hh < 0) hh += 360.0f;
    *h = hh;
    *s = max > 0.0001f ? d / max : 0;
    *v = max;
}

static uint32_t hsv_to_rgb(float h, float s, float v)
{
    const float c = v * s;
    const float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    const float m = v - c;
    float r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; }
    else if (h < 120) { r = x; g = c; }
    else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; }
    else if (h < 300) { r = x; b = c; }
    else { r = c; b = x; }
    const uint32_t ri = (uint32_t)((r + m) * 255.0f + 0.5f);
    const uint32_t gi = (uint32_t)((g + m) * 255.0f + 0.5f);
    const uint32_t bi = (uint32_t)((b + m) * 255.0f + 0.5f);
    return (ri << 16) | (gi << 8) | bi;
}

static void theme_apply(void)
{
    for (int i = 0; i < s_entry_count; i++) {
        const theme_entry_t *e = &s_entries[i];
        lv_color_t c = s_accent;
        switch (e->slot) {
        case 1: c = s_accent2; break;
        case 2: c = s_dim; break;
        case 3: c = s_dim2; break;
        default: break;
        }
        switch (e->prop) {
        case LV_STYLE_ARC_COLOR: lv_obj_set_style_arc_color(e->obj, c, e->part); break;
        case LV_STYLE_TEXT_COLOR: lv_obj_set_style_text_color(e->obj, c, e->part); break;
        case LV_STYLE_IMAGE_RECOLOR: lv_obj_set_style_image_recolor(e->obj, c, e->part); break;
        case LV_STYLE_BG_COLOR: lv_obj_set_style_bg_color(e->obj, c, e->part); break;
        case LV_STYLE_BORDER_COLOR: lv_obj_set_style_border_color(e->obj, c, e->part); break;
        case LV_STYLE_SHADOW_COLOR: lv_obj_set_style_shadow_color(e->obj, c, e->part); break;
        default: break;
        }
    }
}

void ui_theme_set_rgb(uint32_t rgb)
{
    if (rgb == 0) rgb = 0x4D8DFF; /* default blue */
    float h, s, v;
    rgb_to_hsv(rgb, &h, &s, &v);
    if (v < 0.80f) v = 0.80f;
    if (s < 0.55f) s = 0.55f;
    s_accent = lv_color_hex(hsv_to_rgb(h, s, v));
    s_accent2 = lv_color_hex(hsv_to_rgb(fmodf(h + 42.0f, 360.0f), s, v));
    s_dim = lv_color_hex(hsv_to_rgb(h, s * 0.9f, v * 0.52f));
    s_dim2 = lv_color_hex(hsv_to_rgb(h, s * 0.85f, v * 0.28f));
    theme_apply();
}

void ui_theme_init(void)
{
    s_entry_count = 0;
    ui_theme_set_rgb(0);
}

lv_color_t ui_accent(void) { return s_accent; }
lv_color_t ui_accent2(void) { return s_accent2; }
lv_color_t ui_dim(void) { return s_dim; }
lv_color_t ui_dim2(void) { return s_dim2; }

void ui_theme_track(lv_obj_t *obj, lv_style_prop_t prop, lv_part_t part, int slot)
{
    if (!obj || s_entry_count >= THEME_MAX_TRACKED) return;
    s_entries[s_entry_count++] = (theme_entry_t){.obj = obj, .prop = prop, .part = part, .slot = slot};
    /* apply immediately so tracked objects start in the current shade */
    lv_color_t c = s_accent;
    switch (slot) {
    case 1: c = s_accent2; break;
    case 2: c = s_dim; break;
    case 3: c = s_dim2; break;
    default: break;
    }
    switch (prop) {
    case LV_STYLE_ARC_COLOR: lv_obj_set_style_arc_color(obj, c, part); break;
    case LV_STYLE_TEXT_COLOR: lv_obj_set_style_text_color(obj, c, part); break;
    case LV_STYLE_IMAGE_RECOLOR: lv_obj_set_style_image_recolor(obj, c, part); break;
    case LV_STYLE_BG_COLOR: lv_obj_set_style_bg_color(obj, c, part); break;
    case LV_STYLE_BORDER_COLOR: lv_obj_set_style_border_color(obj, c, part); break;
    case LV_STYLE_SHADOW_COLOR: lv_obj_set_style_shadow_color(obj, c, part); break;
    default: break;
    }
}

lv_obj_t *ui_page_create(lv_obj_t *parent)
{
    lv_obj_t *page = lv_obj_create(parent);
    lv_obj_remove_style_all(page);
    lv_obj_set_size(page, UI_W, UI_H);
    lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(page, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(page, LV_OPA_TRANSP, 0);
    return page;
}

lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *text)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color, 0);
    lv_label_set_text(label, text ? text : "");
    return label;
}

void ui_label_set(lv_obj_t *label, const char *text)
{
    if (!label) return;
    const char *shown = lv_label_get_text(label);
    if (shown && text && strcmp(shown, text) == 0) return;
    lv_label_set_text(label, text ? text : "");
}

lv_obj_t *ui_image(lv_obj_t *parent, const void *src, int32_t size, lv_color_t color, lv_opa_t opa)
{
    (void)size;
    lv_obj_t *img = lv_image_create(parent);
    lv_image_set_src(img, src);
    lv_obj_set_style_image_recolor(img, color, 0);
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);
    lv_obj_set_style_image_opa(img, opa, 0);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
    return img;
}

lv_obj_t *ui_icon_row(lv_obj_t *parent, int gap)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, gap, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
    return row;
}

void ui_fmt_time(char *out, size_t size, int ms)
{
    if (!out || size == 0) return;
    if (ms < 0) ms = 0;
    const int total = ms / 1000;
    if (total >= 3600) {
        snprintf(out, size, "%d:%02d:%02d", total / 3600, (total / 60) % 60, total % 60);
    } else {
        snprintf(out, size, "%d:%02d", total / 60, total % 60);
    }
}

static uint32_t utf8_next(const char *s, uint32_t *cp)
{
    const unsigned char c = (unsigned char)s[0];
    if (c < 0x80) {
        *cp = c;
        return 1;
    }
    if ((c & 0xE0) == 0xC0) {
        *cp = ((uint32_t)(c & 0x1F) << 6) | ((unsigned char)s[1] & 0x3F);
        return 2;
    }
    if ((c & 0xF0) == 0xE0) {
        *cp = ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)((unsigned char)s[1] & 0x3F) << 6) |
              ((unsigned char)s[2] & 0x3F);
        return 3;
    }
    *cp = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)((unsigned char)s[1] & 0x3F) << 12) |
          ((uint32_t)((unsigned char)s[2] & 0x3F) << 6) | ((unsigned char)s[3] & 0x3F);
    return 4;
}

static int32_t text_width(const char *text, const lv_font_t *font)
{
    if (!text || !font) return 0;
    int32_t width = 0;
    const char *p = text;
    while (*p) {
        uint32_t cp = 0;
        uint32_t next = 0;
        const uint32_t len = utf8_next(p, &cp);
        if (len == 0) break;
        const char *q = p + len;
        if (*q) {
            uint32_t dummy = 0;
            (void)utf8_next(q, &dummy);
            (void)dummy;
        }
        width += lv_font_get_glyph_width(font, cp, next);
        p = q;
    }
    return width;
}

void ui_ellipsize(char *dst, size_t dst_size, const char *src, const lv_font_t *font, int32_t max_width)
{
    if (!dst || dst_size == 0) return;
    dst[0] = '\0';
    if (!src) return;
    utf8_copy(dst, dst_size, src);
    if (text_width(dst, font) <= max_width) return;
    const char *ellipsis = "…";
    size_t len = strlen(dst);
    while (len > 0) {
        len--;
        while (len > 0 && ((unsigned char)dst[len] & 0xC0) == 0x80) len--;
        char probe[192];
        if (len >= sizeof(probe) - 4) continue;
        memcpy(probe, dst, len);
        strcpy(probe + len, ellipsis);
        if (text_width(probe, font) <= max_width) {
            strcpy(dst, probe);
            return;
        }
    }
    utf8_copy(dst, dst_size, ellipsis);
}

const void *ui_wifi_icon(int rssi)
{
    if (rssi >= -58) return &ic_sig_high;
    if (rssi >= -72) return &ic_sig_medium;
    if (rssi >= -84) return &ic_sig_low;
    return &ic_sig_zero;
}
