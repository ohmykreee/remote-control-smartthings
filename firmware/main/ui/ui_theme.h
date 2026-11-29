/** Shared look & feel of the round UI. */
#pragma once

#include "lvgl.h"

LV_FONT_DECLARE(font_display_12);
LV_FONT_DECLARE(font_display_16);
LV_FONT_DECLARE(font_display_20);
LV_FONT_DECLARE(font_display_28);
LV_FONT_DECLARE(font_display_40);
LV_FONT_DECLARE(font_display_56);
LV_FONT_DECLARE(font_cjk_13);

#define UI_W 240
#define UI_H 240

#define COL_BG        lv_color_hex(0x000000)
#define COL_TEXT      lv_color_hex(0xF2FBF9)
#define COL_TEXT_2    lv_color_hex(0x8FB3AD)
#define COL_TEXT_3    lv_color_hex(0x44605B)
#define COL_ACCENT    lv_color_hex(0x2EE6C5)
#define COL_ACCENT_D  lv_color_hex(0x0F3B35)
#define COL_CYAN      lv_color_hex(0x38BDF8)
#define COL_VIOLET    lv_color_hex(0xA78BFA)
#define COL_PINK      lv_color_hex(0xFB7185)
#define COL_AMBER     lv_color_hex(0xFBBF24)
#define COL_ORANGE    lv_color_hex(0xFB923C)
#define COL_WARN      lv_color_hex(0xF5C451)
#define COL_DANGER    lv_color_hex(0xFF6B6B)
#define COL_OK        lv_color_hex(0x34D399)

#define F_D12 (&font_display_12)
#define F_D16 (&font_display_16)
#define F_D20 (&font_display_20)
#define F_D28 (&font_display_28)
#define F_D40 (&font_display_40)
#define F_D56 (&font_display_56)
/* One CJK face: the full unified block (21369 glyphs) only fits once in the
 * app partition, and full coverage matters more than a second size -- song
 * titles and cities come from the host, which may use any character. */
#define F_CJK13 (&font_cjk_13)
#define F_CJK15 (&font_cjk_13)

/* ---- runtime accent theme (source: the console's pageThemeColor) ---- */

void ui_theme_init(void);
/** rgb 0 selects the built-in blue. Recomputes the derived shades. */
void ui_theme_set_rgb(uint32_t rgb);
lv_color_t ui_accent(void);
lv_color_t ui_accent2(void);
lv_color_t ui_dim(void);
lv_color_t ui_dim2(void);

/** Register an object style that should follow the accent theme. */
void ui_theme_track(lv_obj_t *obj, lv_style_prop_t prop, lv_part_t part, int slot);

/** Transparent full-screen page with no scrolling or default styling. */
lv_obj_t *ui_page_create(lv_obj_t *parent);

/** Simple label helper. */
lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *text);

/**
 * lv_label_set_text that leaves the label alone when the text is unchanged.
 * The pages are polled four times a second and must not invalidate themselves
 * (and the display) for values that did not move.
 */
void ui_label_set(lv_obj_t *label, const char *text);

/** Tinted A8 icon. */
lv_obj_t *ui_image(lv_obj_t *parent, const void *src, int32_t size, lv_color_t color, lv_opa_t opa);

/** Icon + label row used for compact metrics. */
lv_obj_t *ui_icon_row(lv_obj_t *parent, int gap);

/** Format helper: "1:23" from milliseconds. */
void ui_fmt_time(char *out, size_t size, int ms);

/** Signal bars for an RSSI in dBm: four glyphs, not one tinted four ways. */
const void *ui_wifi_icon(int rssi);

/** Trim a UTF-8 string to fit a pixel width using the given font, adding an ellipsis. */
void ui_ellipsize(char *dst, size_t dst_size, const char *src, const lv_font_t *font, int32_t max_width);
