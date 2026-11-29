/** UI framework: five swipeable pages, setup flow and update loop. */
#pragma once

#include <stdbool.h>
#include "app_state.h"
#include "lvgl.h"

typedef struct {
    void (*media_action)(const char *action);
    /** Long press: open the Wi-Fi picker. */
    void (*open_setup)(void);
} ui_actions_t;

void ui_init(const ui_actions_t *actions);
const ui_actions_t *ui_actions(void);

void ui_show_main(void);

/** Jump to a page without animation (console/debug helper). */
void ui_select_page(int index);
void ui_show_setup(void);
bool ui_setup_visible(void);

/** Address screen (QR + temporary access point), opened by a long press. */
void ui_show_config(void);
void ui_hide_config(void);
bool ui_config_visible(void);

/* ---- setup flow (ui/ui_setup.c) ---- */

/** Build the setup screens; returns the one to show first. */
lv_obj_t *ui_setup_init(void);

/** The screen the current provisioning phase belongs on. */
lv_obj_t *ui_setup_screen(void);

/** The address screen itself, for the long-press overlay. */
lv_obj_t *ui_setup_config_screen(void);

/**
 * Refresh (and, when needed, switch) the setup UI.
 * @param setup_active   the provisioning screens own the display
 * @param config_active  the long-press address screen is on top
 */
void ui_setup_poll(bool setup_active, bool config_active);

/** Host preview only: fill the passphrase field so the keyboard renders with text. */
void ui_setup_preview_text(const char *text);

/* page builders */
lv_obj_t *ui_clock_create(lv_obj_t *parent);
void ui_clock_update(const app_state_t *st);
lv_obj_t *ui_weather_create(lv_obj_t *parent);
void ui_weather_update(const app_state_t *st);
lv_obj_t *ui_music_create(lv_obj_t *parent);
void ui_music_update(const app_state_t *st);
lv_obj_t *ui_fish_create(lv_obj_t *parent);
void ui_fish_update(const app_state_t *st);
lv_obj_t *ui_perf_create(lv_obj_t *parent);
void ui_perf_update(const app_state_t *st);

/** Weather code helpers shared by the clock and weather pages. */
const void *ui_weather_icon(int code, bool is_day);
const void *ui_weather_icon_small(int code, bool is_day);
const char *ui_weather_text(int code);
