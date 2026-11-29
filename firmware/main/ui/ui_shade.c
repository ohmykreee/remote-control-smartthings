#include "ui_shade.h"

#include <stdio.h>
#include <string.h>

#include "config.h"
#include "drivers/display.h"
#include "drivers/imu.h"
#include "ui.h"
#include "ui_config.h"
#include "ui_icons.h"
#include "ui_theme.h"

#define SHADE_PAGES 2
#define SHADE_SLIDE_MS 180
#define SHADE_FLIP_MS 180
#define BRIGHT_STEP 10
#define BRIGHT_MIN 5

static lv_obj_t *s_main;
static lv_obj_t *s_blank;
static lv_obj_t *s_shade;
static lv_obj_t *s_pages;
static lv_obj_t *s_page[SHADE_PAGES];
static lv_obj_t *s_dots[SHADE_PAGES];
static lv_obj_t *s_bright_label;
static lv_obj_t *s_rotate_btn;
static lv_obj_t *s_rotate_label;
static ui_config_t s_cfg;

static int s_page_now;
static int s_bright_seen;
static bool s_rotate_shown;
static lv_color_t s_accent_seen;
static bool s_visible;
static bool s_animating;
static bool s_flip_anim;
static bool s_bright_dirty;
static bool s_asleep;

/* ---- panel chrome ---- */

static lv_obj_t *tile(lv_obj_t *parent, int w, int h, bool round)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(obj, round ? LV_RADIUS_CIRCLE : 12, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x0C1A18), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(obj, COL_ACCENT_D, LV_STATE_PRESSED);
    lv_obj_set_style_border_color(obj, lv_color_hex(0x1C3B36), 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    return obj;
}

static void glyph(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *text)
{
    lv_obj_t *label = ui_label(parent, font, color, text);
    lv_obj_center(label);
}

static lv_obj_t *icon_note(lv_obj_t *parent, const void *icon, lv_color_t color, const char *text)
{
    lv_obj_t *row = ui_icon_row(parent, 6);
    ui_image(row, icon, 16, color, LV_OPA_COVER);
    ui_label(row, F_CJK13, COL_TEXT, text);
    lv_obj_center(row);
    return row;
}

/* ---- brightness ---- */

static int bright_value(void)
{
    const int v = config_get()->brightness;
    return v >= BRIGHT_MIN ? v : 80;
}

static void bright_label_update(void)
{
    if (!s_bright_label) return;
    char buf[8];
    snprintf(buf, sizeof(buf), "%d%%", s_bright_seen);
    lv_label_set_text(s_bright_label, buf);
}

static void bright_apply(int percent)
{
    if (percent < BRIGHT_MIN) percent = BRIGHT_MIN;
    if (percent > 100) percent = 100;
    if (percent == s_bright_seen) return;
    s_bright_seen = percent;
    s_bright_dirty = true;
    config_mut()->brightness = (uint8_t)percent;
    display_set_brightness((uint8_t)percent);
    bright_label_update();
}

static void bright_save(void)
{
    if (!s_bright_dirty) return;
    s_bright_dirty = false;
    config_save();
}

static void bright_step_cb(lv_event_t *e)
{
    const int step = (int)(intptr_t)lv_event_get_user_data(e);
    bright_apply(s_bright_seen + step);
}

static void screen_off_cb(lv_event_t *e)
{
    (void)e;
    ui_shade_sleep();
}

static void rotate_update(void)
{
    if (!s_rotate_btn || !s_rotate_label) return;
    const bool on = imu_auto_rotate();
    s_rotate_shown = on;
    lv_label_set_text(s_rotate_label, on ? "自动旋转 开" : "自动旋转 关");
    lv_obj_set_style_text_color(s_rotate_label, on ? COL_TEXT : COL_TEXT_3, 0);
    lv_obj_set_style_border_color(s_rotate_btn, on ? ui_accent() : lv_color_hex(0x1C3B36), 0);
}

void ui_shade_set_auto_rotate(bool on)
{
    imu_set_auto_rotate(on);
    config_mut()->auto_rotate = on ? 1 : 0;
    config_save();
    app_state_lock();
    app_state_mut()->auto_rotate = on;
    app_state_unlock();
    app_state_mark_dirty(ST_DIRTY_DEVICE);
    rotate_update();
}

static void rotate_cb(lv_event_t *e)
{
    (void)e;
    ui_shade_set_auto_rotate(!imu_auto_rotate());
}

static lv_obj_t *build_bright_page(lv_obj_t *parent)
{
    lv_obj_t *page = ui_page_create(parent);

    lv_obj_t *title = ui_icon_row(page, 7);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, -84);
    ui_image(title, &ic_sun_s, 18, COL_AMBER, LV_OPA_COVER);
    ui_label(title, F_CJK13, COL_TEXT, "亮度");

    lv_obj_t *minus = tile(page, 50, 50, true);
    lv_obj_align(minus, LV_ALIGN_CENTER, -62, -8);
    lv_obj_add_event_cb(minus, bright_step_cb, LV_EVENT_CLICKED, (void *)(intptr_t)-BRIGHT_STEP);
    glyph(minus, F_D28, COL_TEXT, "-");

    s_bright_label = ui_label(page, F_D28, COL_TEXT, "80%");
    lv_obj_align(s_bright_label, LV_ALIGN_CENTER, 0, -8);

    lv_obj_t *plus = tile(page, 50, 50, true);
    lv_obj_align(plus, LV_ALIGN_CENTER, 62, -8);
    lv_obj_add_event_cb(plus, bright_step_cb, LV_EVENT_CLICKED, (void *)(intptr_t)BRIGHT_STEP);
    glyph(plus, F_D28, COL_TEXT, "+");

    lv_obj_t *off = tile(page, 126, 30, false);
    lv_obj_align(off, LV_ALIGN_CENTER, 0, 46);
    icon_note(off, &ic_moon_s, COL_TEXT_2, "关闭屏幕");
    lv_obj_add_event_cb(off, screen_off_cb, LV_EVENT_CLICKED, NULL);

    /* auto rotate on/off, within reach under "screen off" */
    s_rotate_btn = tile(page, 126, 30, false);
    lv_obj_align(s_rotate_btn, LV_ALIGN_CENTER, 0, 82);
    lv_obj_t *row = ui_icon_row(s_rotate_btn, 5);
    ui_image(row, &ic_refresh, 16, COL_TEXT_2, LV_OPA_COVER);
    s_rotate_label = ui_label(row, F_CJK13, COL_TEXT, "自动旋转 开");
    lv_obj_center(row);
    lv_obj_add_event_cb(s_rotate_btn, rotate_cb, LV_EVENT_CLICKED, NULL);
    rotate_update();
    return page;
}

/* ---- QR / address page ---- */

static void shade_wifi_cb(void)
{
    ui_shade_close();
    const ui_actions_t *actions = ui_actions();
    if (actions && actions->open_setup) actions->open_setup();
}

static lv_obj_t *build_config_page(lv_obj_t *parent)
{
    lv_obj_t *page = ui_page_create(parent);
    static const ui_config_layout_t layout = {
        .title_y = -86,
        .ip_y = -63,
        .qr_y = -8,
        .qr_size = 80,
        .hint_y = 42,
        .switch_y = 64,
        .link_y = 86,
        .wifi_cb = shade_wifi_cb,
    };
    ui_config_build(&s_cfg, page, &layout);
    return page;
}

/* ---- pages, dots, slide ---- */

static void slide_exec(void *var, int32_t value)
{
    lv_obj_set_y((lv_obj_t *)var, value);
}

static void flip_exec(void *var, int32_t value)
{
    lv_obj_set_x((lv_obj_t *)var, value);
}

static void dots_update(void)
{
    for (int i = 0; i < SHADE_PAGES; i++) {
        const bool on = (i == s_page_now);
        lv_obj_set_size(s_dots[i], on ? 14 : 6, 6);
        lv_obj_set_style_bg_color(s_dots[i], on ? ui_accent() : COL_TEXT_3, 0);
    }
}

static void pages_normalize(void)
{
    for (int i = 0; i < SHADE_PAGES; i++) lv_obj_set_x(s_page[i], i * UI_W);
    lv_obj_set_x(s_pages, -s_page_now * UI_W);
    s_flip_anim = false;
}

static void flip_ready(lv_anim_t *anim)
{
    (void)anim;
    pages_normalize();
}

static void shade_goto(int next, bool animate)
{
    next = (next + SHADE_PAGES) % SHADE_PAGES;
    if (next == s_page_now) {
        dots_update();
        return;
    }
    const int dir = (next > s_page_now) ? 1 : -1;
    const int base = -s_page_now * UI_W;
    lv_obj_set_x(s_page[next], -base + dir * UI_W);
    if (!animate) {
        s_page_now = next;
        pages_normalize();
        dots_update();
        return;
    }
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, s_pages);
    lv_anim_set_values(&anim, base, base - dir * UI_W);
    lv_anim_set_duration(&anim, SHADE_FLIP_MS);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, flip_exec);
    lv_anim_set_ready_cb(&anim, flip_ready);
    lv_anim_start(&anim);
    s_flip_anim = true;
    s_page_now = next;
    dots_update();
}

static void slide_ready(lv_anim_t *anim)
{
    (void)anim;
    s_animating = false;
}

static void slide_out_ready(lv_anim_t *anim)
{
    (void)anim;
    s_animating = false;
    s_visible = false;
    lv_obj_add_flag(s_shade, LV_OBJ_FLAG_HIDDEN);
}

static void slide_start(int from, int to, void (*ready)(lv_anim_t *))
{
    s_animating = true;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, s_shade);
    lv_anim_set_values(&anim, from, to);
    lv_anim_set_duration(&anim, SHADE_SLIDE_MS);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, slide_exec);
    lv_anim_set_ready_cb(&anim, ready);
    lv_anim_start(&anim);
}

static void hide_now(void)
{
    lv_anim_delete(s_shade, slide_exec);
    lv_anim_delete(s_pages, flip_exec);
    lv_obj_set_y(s_shade, -UI_H);
    lv_obj_add_flag(s_shade, LV_OBJ_FLAG_HIDDEN);
    s_visible = false;
    s_animating = false;
    pages_normalize();
}

static void grab_cb(lv_event_t *e)
{
    (void)e;
    ui_shade_close();
}

void ui_shade_init(lv_obj_t *screen)
{
    s_main = screen;

    s_shade = lv_obj_create(screen);
    lv_obj_remove_style_all(s_shade);
    lv_obj_set_size(s_shade, UI_W, UI_H);
    lv_obj_set_pos(s_shade, 0, -UI_H);
    lv_obj_set_style_bg_color(s_shade, lv_color_hex(0x040B0A), 0);
    lv_obj_set_style_bg_opa(s_shade, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_shade, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_shade, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s_shade, LV_OBJ_FLAG_HIDDEN);

    /* grabber: the handle that says "pull me back up" */
    lv_obj_t *grab = lv_obj_create(s_shade);
    lv_obj_remove_style_all(grab);
    lv_obj_set_size(grab, 34, 4);
    lv_obj_set_style_radius(grab, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(grab, lv_color_hex(0x24443E), 0);
    lv_obj_set_style_bg_opa(grab, LV_OPA_COVER, 0);
    lv_obj_align(grab, LV_ALIGN_CENTER, 0, -110);
    lv_obj_add_flag(grab, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(grab, grab_cb, LV_EVENT_CLICKED, NULL);

    s_pages = lv_obj_create(s_shade);
    lv_obj_remove_style_all(s_pages);
    lv_obj_set_size(s_pages, UI_W * SHADE_PAGES, UI_H);
    lv_obj_set_pos(s_pages, 0, 0);
    lv_obj_remove_flag(s_pages, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(s_pages, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(s_pages, LV_OPA_TRANSP, 0);

    s_page[0] = build_bright_page(s_pages);
    s_page[1] = build_config_page(s_pages);
    for (int i = 0; i < SHADE_PAGES; i++) lv_obj_set_pos(s_page[i], i * UI_W, 0);

    /* page dots: created last so they float over both panels */
    lv_obj_t *dots = lv_obj_create(s_shade);
    lv_obj_remove_style_all(dots);
    lv_obj_set_size(dots, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(dots, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(dots, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(dots, 6, 0);
    lv_obj_remove_flag(dots, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(dots, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(dots, LV_ALIGN_CENTER, 0, 106);

    for (int i = 0; i < SHADE_PAGES; i++) {
        s_dots[i] = lv_obj_create(dots);
        lv_obj_remove_style_all(s_dots[i]);
        lv_obj_set_size(s_dots[i], 6, 6);
        lv_obj_set_style_radius(s_dots[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(s_dots[i], COL_TEXT_3, 0);
        lv_obj_set_style_bg_opa(s_dots[i], LV_OPA_COVER, 0);
        lv_obj_remove_flag(s_dots[i], LV_OBJ_FLAG_CLICKABLE);
    }

    s_bright_seen = bright_value();
    if (config_get()->brightness != s_bright_seen) config_mut()->brightness = (uint8_t)s_bright_seen;
    s_accent_seen = ui_accent();
    bright_label_update();
    dots_update();

    /* a pure black screen: brightness 0 does not go fully dark on every panel */
    s_blank = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_blank);
    lv_obj_set_style_bg_color(s_blank, COL_BG, 0);
    lv_obj_set_style_bg_opa(s_blank, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_blank, LV_OBJ_FLAG_SCROLLABLE);
}

void ui_shade_show(int page)
{
    if (s_asleep) return;
    if (page < 0 || page >= SHADE_PAGES) page = 0;
    if (!s_visible) {
        shade_goto(page, false);
        lv_obj_remove_flag(s_shade, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(s_shade);
        lv_obj_set_y(s_shade, -UI_H);
        s_visible = true;
        if (page == 1) ui_config_refresh(&s_cfg);
        bright_label_update();
        slide_start(-UI_H, 0, slide_ready);
    } else if (!s_animating) {
        shade_goto(page, true);
    }
}

void ui_shade_close(void)
{
    if (!s_visible) return;
    bright_save();
    if (s_animating) {
        /* still sliding in (or already out): finish at once, so a screen
         * change can never leave the shade floating over the pages */
        hide_now();
        return;
    }
    slide_start(lv_obj_get_y(s_shade), -UI_H, slide_out_ready);
}

void ui_shade_swipe(int dir)
{
    if (!s_visible || s_animating || s_flip_anim) return;
    shade_goto(s_page_now + (dir < 0 ? 1 : -1), true);
}

void ui_shade_poll(void)
{
    if (!s_visible) return;
    ui_config_refresh(&s_cfg);
    if (bright_value() != s_bright_seen) {
        s_bright_seen = bright_value();
        bright_label_update();
    }
    if (!lv_color_eq(s_accent_seen, ui_accent())) {
        s_accent_seen = ui_accent();
        dots_update();
        rotate_update();
    }
    if (s_rotate_shown != imu_auto_rotate()) rotate_update();
}

bool ui_shade_visible(void)
{
    return s_visible;
}

bool ui_shade_animating(void)
{
    return s_animating;
}

void ui_shade_sleep(void)
{
    if (s_asleep) return;
    s_asleep = true;
    bright_save();
    hide_now();
    /* belt and braces: the driver may not have a true "backlight off", so the
     * panel itself shows nothing but black */
    display_set_brightness(0);
    lv_screen_load(s_blank);
}

bool ui_shade_wake(void)
{
    if (!s_asleep) return false;
    s_asleep = false;
    lv_screen_load(s_main);
    display_set_brightness((uint8_t)bright_value());
    bright_label_update();
    return true;
}

bool ui_shade_asleep(void)
{
    return s_asleep;
}
