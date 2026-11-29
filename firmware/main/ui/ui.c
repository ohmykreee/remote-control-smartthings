#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "drivers/touch.h"
#include "ui_ring.h"
#include "ui_theme.h"
#include "util.h"

#define PAGE_COUNT 5

static lv_obj_t *s_screen;
static lv_obj_t *s_pages;
static lv_obj_t *s_page[PAGE_COUNT];
static lv_obj_t *s_setup;
static int s_current;
static bool s_animating;
static bool s_setup_active;
static bool s_config_active;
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
    lv_anim_set_duration(&anim, 260);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, container_anim);
    lv_anim_set_ready_cb(&anim, anim_ready);
    lv_anim_start(&anim);
    s_current = next;
}

static void swipe_cb(int dir)
{
    if (s_setup_active || s_config_active || s_animating) return;
    /* finger moved left -> next page */
    goto_page(s_current + (dir < 0 ? 1 : -1), dir < 0 ? 1 : -1, true);
}

static void long_press_cb(void)
{
    /* A long press anywhere on the pages opens the address screen: the QR for
     * the settings page, the switch for the temporary access point. */
    if (s_setup_active) return;
    if (s_config_active) {
        ui_hide_config();
        return;
    }
    ui_show_config();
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
    ui_setup_poll(s_setup_active, s_config_active);
    if (s_setup_active || s_config_active) return;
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


    s_setup = ui_setup_init();

    lv_screen_load(s_screen);
    s_current = 0;
    normalize_pages();

    touch_set_swipe_cb(swipe_cb);
    touch_set_long_press_cb(long_press_cb);

    lv_timer_create(ui_timer_cb, 250, NULL);
    refresh_all();
}

void ui_select_page(int index)
{
    if (index < 0 || index >= PAGE_COUNT) return;
    s_current = index;
    s_animating = false;
    normalize_pages();
}

void ui_show_config(void)
{
    if (s_setup_active || s_config_active) return;
    s_config_active = true;
    lv_screen_load_anim(ui_setup_config_screen(), LV_SCR_LOAD_ANIM_FADE_IN, 200, 0, false);
    ui_setup_poll(false, true);
}

void ui_hide_config(void)
{
    if (!s_config_active) return;
    s_config_active = false;
    if (!s_setup_active) {
        lv_screen_load_anim(s_screen, LV_SCR_LOAD_ANIM_FADE_IN, 180, 0, false);
        refresh_all();
    }
}

bool ui_config_visible(void)
{
    return s_config_active;
}

void ui_show_main(void)
{
    if (!s_setup_active) return;
    s_setup_active = false;
    s_config_active = false;
    lv_screen_load_anim(s_screen, LV_SCR_LOAD_ANIM_FADE_IN, 220, 0, false);
    refresh_all();
}

void ui_show_setup(void)
{
    if (s_setup_active) return;
    s_setup_active = true;
    s_config_active = false;
    s_setup = ui_setup_screen();
    lv_screen_load_anim(s_setup, LV_SCR_LOAD_ANIM_FADE_IN, 220, 0, false);
    ui_setup_poll(true, false);
}

bool ui_setup_visible(void)
{
    return s_setup_active;
}
