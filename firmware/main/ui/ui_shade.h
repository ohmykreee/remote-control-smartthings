/**
 * Pull-down shade: two panels that slide down over the pages.
 *
 * Page 1 dims the backlight or switches the panel off (a tap wakes it again),
 * page 2 is the address screen -- QR code, IP and the temporary access point
 * switch. Swipe down anywhere on a page to pull it in, swipe sideways to flip
 * between the panels, swipe up (or tap the grabber) to put it away.
 */
#pragma once

#include <stdbool.h>

#include "lvgl.h"

/** Build the shade over `screen` (the page screen it belongs to). */
void ui_shade_init(lv_obj_t *screen);

bool ui_shade_visible(void);
bool ui_shade_animating(void);

/** Pull the shade down, optionally on a given panel (0 = brightness, 1 = QR). */
void ui_shade_show(int page);
void ui_shade_close(void);

/** Horizontal swipe inside the shade: dir < 0 means the finger moved left. */
void ui_shade_swipe(int dir);

/** Refresh link state while the panel is on screen; call from the UI timer. */
void ui_shade_poll(void);

/** Black the panel out; the next touch only wakes it. */
void ui_shade_sleep(void);
bool ui_shade_asleep(void);

/** Called for every new touch: true when the panel was off and just woke up. */
bool ui_shade_wake(void);

/** Turn the IMU driven auto rotation on or off, the same way the shade
 *  toggle does: driver, config and the server view stay in sync. */
void ui_shade_set_auto_rotate(bool on);
