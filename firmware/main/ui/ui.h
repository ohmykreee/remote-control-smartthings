/** UI framework: five swipeable pages, pull-down shade and setup flow. */
#pragma once

#include <stdbool.h>
#include "app_state.h"
#include "lvgl.h"

typedef struct {
    void (*media_action)(const char *action);
    /** Reopen the Wi-Fi picker ("换 Wi-Fi" in the shade, console command). */
    void (*open_setup)(void);
} ui_actions_t;

void ui_init(const ui_actions_t *actions);
const ui_actions_t *ui_actions(void);

void ui_show_main(void);

/** Jump to a page without animation (console/debug helper). */
void ui_select_page(int index);

/**
 * Rotate the panel and the touch mapping together, then repaint the whole
 * screen (a partial repaint would keep the old orientation's residue).
 */
void ui_set_rotation(uint8_t rotation);

/** Calibration: boxes A (top-left) and B (bottom-right) at a fixed rotation. */
void ui_orient_test(int rotation);
void ui_orient_exit(void);
void ui_show_setup(void);
bool ui_setup_visible(void);

/* ---- setup flow (ui/ui_setup.c) ---- */

/** Build the setup screens; returns the one to show first. */
lv_obj_t *ui_setup_init(void);

/** The screen the current provisioning phase belongs on. */
lv_obj_t *ui_setup_screen(void);

/**
 * Refresh (and, when needed, switch) the setup UI.
 * @param setup_active   the provisioning screens own the display
 */
void ui_setup_poll(bool setup_active);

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
