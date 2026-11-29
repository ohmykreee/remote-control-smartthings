#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "ui_ring.h"
#include "ui_shade.h"
#include "ui_theme.h"
#include "util.h"

#include "drivers/display.h"
#include "drivers/imu.h"
#include "drivers/touch.h"
#include "esp_log.h"

#define PAGE_COUNT 5

static lv_obj_t *s_screen;
static lv_obj_t *s_pages;
static lv_obj_t *s_page[PAGE_COUNT];
static lv_obj_t *s_setup;
static int s_current;
static bool s_animating;
static bool s_setup_active;
static bool s_orient_active;
static ui_actions_t s_actions;
static uint32_t s_theme_seen;

const ui_actions_t *ui_actions(void)
{
    return &s_actions;
}

static void container_anim(void *var, int32_t value)
{
    lv_obj_set_x((lv_obj_t *)var, value);
}

static void normalize_pages(void)
{
    for (int i = 0; i < PAGE_COUNT; i++) {
        lv_obj_set_x(s_page[i], i * UI_W);
    }
    lv_obj_set_x(s_pages, -s_current * UI_W);
    s_animating = false;
}

static void anim_ready(lv_anim_t *anim)
{
    (void)anim;
    normalize_pages();
}

static void goto_page(int next, int dir, bool animate)
{
    next = (next + PAGE_COUNT) % PAGE_COUNT;
    if (s_animating || next == s_current) return;
    const int base = -s_current * UI_W;
    lv_obj_set_x(s_page[next], -base + dir * UI_W);
    if (!animate) {
        s_current = next;
        normalize_pages();
        return;
    }
    s_animating = true;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, s_pages);
    lv_anim_set_values(&anim, base, base - dir * UI_W);
    lv_anim_set_duration(&anim, 200);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, container_anim);
    lv_anim_set_ready_cb(&anim, anim_ready);
    lv_anim_start(&anim);
    s_current = next;
}

static void swipe_cb(int dir)
{
    if (s_setup_active || ui_shade_asleep()) return;
    if (ui_shade_visible()) {
        ui_shade_swipe(dir);
        return;
    }
    if (s_animating) return;
    /* finger moved left -> next page */
    goto_page(s_current + (dir < 0 ? 1 : -1), dir < 0 ? 1 : -1, true);
}

static void vswipe_cb(int dir)
{
    if (s_setup_active || ui_shade_asleep() || s_animating) return;
    if (ui_shade_visible()) {
        if (dir < 0) ui_shade_close();
        return;
    }
    if (dir > 0) ui_shade_show(0); /* pulled down from a page */
}

static bool press_cb(void)
{
    return ui_shade_wake();
}

static void refresh_all(void)
{
    app_state_t st;
    app_state_snapshot(&st);
    ui_clock_update(&st);
    ui_weather_update(&st);
    ui_music_update(&st);
    ui_fish_update(&st);
    ui_perf_update(&st);
}

static void ui_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    /* the calibration screen must not be swapped out underneath the finger */
    ui_setup_poll(s_setup_active && !s_orient_active);
    ui_shade_poll();
    if (s_setup_active || s_orient_active || ui_shade_asleep()) return;
    app_state_t st;
    app_state_snapshot(&st);
    const uint32_t dirty = app_state_take_dirty();

    if ((dirty & ST_DIRTY_THEME) || st.theme_color != s_theme_seen) {
        s_theme_seen = st.theme_color;
        ui_theme_set_rgb(st.theme_color);
        refresh_all();
    }

    ui_clock_update(&st);
    ui_music_update(&st);
    if (dirty & (ST_DIRTY_WEATHER | ST_DIRTY_LINK | ST_DIRTY_DEVICE)) ui_weather_update(&st);
    if (dirty & (ST_DIRTY_ACCOUNT | ST_DIRTY_SESSIONS | ST_DIRTY_LINK)) ui_fish_update(&st);
    if (dirty & (ST_DIRTY_PERF | ST_DIRTY_LINK)) ui_perf_update(&st);
    if (dirty & ST_DIRTY_ALL) {
        /* first pass / reconnection: make sure every page shows current data */
        static bool once;
        if (!once) {
            once = true;
            refresh_all();
        }
    }
}

void ui_init(const ui_actions_t *actions)
{
    if (actions) s_actions = *actions;
    ui_theme_init();

    s_screen = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_screen);
    lv_obj_set_style_bg_color(s_screen, COL_BG, 0);
    lv_obj_set_style_bg_opa(s_screen, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_screen, LV_OBJ_FLAG_SCROLLABLE);

    s_pages = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_pages);
    lv_obj_set_size(s_pages, UI_W * PAGE_COUNT, UI_H);
    lv_obj_set_pos(s_pages, 0, 0);
    lv_obj_remove_flag(s_pages, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(s_pages, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(s_pages, LV_OPA_TRANSP, 0);

    s_page[0] = ui_clock_create(s_pages);
    s_page[1] = ui_weather_create(s_pages);
    s_page[2] = ui_music_create(s_pages);
    s_page[3] = ui_fish_create(s_pages);
    s_page[4] = ui_perf_create(s_pages);
    for (int i = 0; i < PAGE_COUNT; i++) lv_obj_set_pos(s_page[i], i * UI_W, 0);

    ui_shade_init(s_screen);

    s_setup = ui_setup_init();

    lv_screen_load(s_screen);
    s_current = 0;
    normalize_pages();

    touch_set_swipe_cb(swipe_cb);
    touch_set_vswipe_cb(vswipe_cb);
    touch_set_press_cb(press_cb);

    lv_timer_create(ui_timer_cb, 250, NULL);
    refresh_all();
}

void ui_set_rotation(uint8_t rotation)
{
    rotation &= 3;
    lv_lock();
    display_set_rotation(rotation);
    touch_set_rotation(rotation);
    /* the panel's scan order just changed: every pixel on it is stale, and a
     * partial repaint would leave rings of the old orientation behind */
    lv_obj_t *screen = lv_screen_active();
    if (screen) lv_obj_invalidate(screen);
    lv_unlock();

    app_state_lock();
    app_state_mut()->rotation = rotation;
    app_state_unlock();
    app_state_mark_dirty(ST_DIRTY_DEVICE);
    /* keep the gravity tracker in step, otherwise it keeps insisting on the
     * rotation it picked before and a manual change looks stuck */
    imu_set_rotation(rotation);
}

void ui_select_page(int index)
{
    if (index < 0 || index >= PAGE_COUNT) return;
    s_current = index;
    s_animating = false;
    normalize_pages();
}

/* ---- orientation calibration screen -------------------------------------
 * Two boxes mark known LVGL corners; tapping one logs where the finger really
 * was on the glass, which pins down the framebuffer -> panel mapping of the
 * current rotation. Auto rotation is frozen while the screen is up. */

static lv_obj_t *s_orient;
static lv_obj_t *s_orient_rot;
static bool s_orient_auto_was;

static void orient_tap_cb(lv_event_t *e)
{
    const char *tag = (const char *)lv_event_get_user_data(e);
    lv_obj_t *box = lv_event_get_current_target(e);
    lv_point_t p = {0, 0};
    lv_indev_t *indev = lv_indev_active();
    if (indev) lv_indev_get_point(indev, &p);
    uint16_t rx = 0, ry = 0;
    touch_last_point(&rx, &ry);
    float ax = 0, ay = 0, az = 0;
    imu_accel(&ax, &ay, &az);
    /* One line carries the answer and the pose it was given in, so the two can
     * never be paired up wrongly: which marker the finger called "top" plus the
     * gravity vector of exactly that moment. */
    ESP_LOGI("orient", "%s: lvgl %d,%d box %d,%d raw %u,%u grav %.2f,%.2f,%.2f", tag ? tag : "?",
             (int)p.x, (int)p.y, (int)lv_obj_get_x(box), (int)lv_obj_get_y(box),
             (unsigned)rx, (unsigned)ry, (double)ax, (double)ay, (double)az);
}

static lv_obj_t *orient_box(lv_obj_t *parent, int x, int y, uint32_t rgb, const char *tag)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, 44, 44);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_style_bg_color(box, lv_color_hex(rgb), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(box, 10, 0);
    lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(box, orient_tap_cb, LV_EVENT_CLICKED, (void *)tag);
    lv_obj_t *label = ui_label(box, F_D20, COL_BG, tag);
    lv_obj_center(label);
    return box;
}

/* any tap that misses a marker still tells us where the finger landed */
static void orient_bg_cb(lv_event_t *e)
{
    lv_point_t p = {0, 0};
    lv_indev_t *indev = lv_indev_active();
    if (indev) lv_indev_get_point(indev, &p);
    uint16_t rx = 0, ry = 0;
    touch_last_point(&rx, &ry);
    ESP_LOGI("orient", "bg: lvgl %d,%d raw %u,%u", (int)p.x, (int)p.y, (unsigned)rx, (unsigned)ry);
}

void ui_orient_test(int rotation)
{
    rotation &= 3;
    if (!s_orient) {
        s_orient = lv_obj_create(NULL);
        lv_obj_remove_style_all(s_orient);
        lv_obj_set_style_bg_color(s_orient, COL_BG, 0);
        lv_obj_set_style_bg_opa(s_orient, LV_OPA_COVER, 0);
        lv_obj_remove_flag(s_orient, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(s_orient, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(s_orient, orient_bg_cb, LV_EVENT_CLICKED, NULL);
        orient_box(s_orient, 98, 28, 0xFF3B30, "T");
        orient_box(s_orient, 168, 98, 0xFF9F0A, "R");
        orient_box(s_orient, 98, 168, 0x30D158, "B");
        orient_box(s_orient, 28, 98, 0xBF5AF2, "L");
        s_orient_rot = ui_label(s_orient, F_D20, COL_TEXT, "ROT 0");
        lv_obj_center(s_orient_rot);
    }
    lv_label_set_text_fmt(s_orient_rot, "ROT %d", rotation);
    if (!s_orient_active) s_orient_auto_was = imu_auto_rotate();
    s_orient_active = true;
    imu_set_auto_rotate(false);
    ui_set_rotation((uint8_t)rotation);
    lv_screen_load(s_orient);
}

void ui_orient_exit(void)
{
    s_orient_active = false;
    imu_set_auto_rotate(s_orient_auto_was);
    if (s_orient && lv_screen_active() == s_orient) lv_screen_load(s_screen);
    refresh_all();
}

void ui_show_main(void)
{
    /* the calibration screen owns the panel until it is dismissed */
    if (s_orient_active) return;
    s_setup_active = false;
    if (lv_screen_active() != s_screen) {
        lv_screen_load_anim(s_screen, LV_SCR_LOAD_ANIM_FADE_IN, 220, 0, false);
    }
    refresh_all();
}

void ui_show_setup(void)
{
    if (s_orient_active) return;
    if (s_setup_active) return;
    s_setup_active = true;
    ui_shade_close();
    s_setup = ui_setup_screen();
    lv_screen_load_anim(s_setup, LV_SCR_LOAD_ANIM_FADE_IN, 220, 0, false);
    ui_setup_poll(true);
}

bool ui_setup_visible(void)
{
    return s_setup_active;
}
