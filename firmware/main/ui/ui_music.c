#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "drivers/touch.h"
#include "ui_icons.h"
#include "ui_ring.h"
#include "ui_theme.h"
#include "util.h"

static lv_obj_t *s_page;
static lv_obj_t *s_title;
static lv_obj_t *s_artist;
static lv_obj_t *s_times;
static lv_obj_t *s_play_icon;
static lv_obj_t *s_prev_icon;
static lv_obj_t *s_next_icon;
static lv_obj_t *s_ring;
static lv_color_t s_ring_colour;
static int s_ring_span = -1;
static bool s_playing_shown;
static bool s_artist_dim;
static int s_prev_opa = -1;
static int s_next_opa = -1;

static void button_clicked(lv_event_t *e)
{
    if (touch_swiped_recently()) return;
    const char *action = (const char *)lv_event_get_user_data(e);
    if (action && ui_actions() && ui_actions()->media_action) {
        ui_actions()->media_action(action);
    }
}

static lv_obj_t *make_button(lv_obj_t *parent, const void *icon, int x, int size, const char *action,
                             lv_obj_t **icon_out)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x0A1513), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(0x1F4A44), 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_add_event_cb(btn, button_clicked, LV_EVENT_CLICKED, (void *)action);
    lv_obj_align(btn, LV_ALIGN_CENTER, x, 40);
    lv_obj_t *img = ui_image(btn, icon, 0, COL_TEXT, LV_OPA_COVER);
    lv_obj_center(img);
    if (icon_out) *icon_out = img;
    return btn;
}

lv_obj_t *ui_music_create(lv_obj_t *parent)
{
    s_page = ui_page_create(parent);

    /* progress ring: one solid arc in the live accent colour, starting at
     * 9 o'clock and running clockwise all the way round */
    s_ring = ui_ring_arc_rot(s_page, UI_RING_RADIUS, UI_RING_WIDTH, ui_accent(), 255, 180);
    ui_ring_arc_set(s_ring, 0, 0);
    lv_obj_add_flag(s_ring, LV_OBJ_FLAG_HIDDEN);

    /* Two lines at most: the label box is two lines tall and LVGL puts dots at
     * the end of whatever does not fit, so a long track name cannot push the
     * artist and the buttons off the panel. */
    s_title = ui_label(s_page, F_CJK15, COL_TEXT, "暂无音乐");
    /* 168 px keeps both lines inside the ring at this height, where the circle
     * is narrower than the screen; anything longer is cut with dots. */
    lv_obj_set_width(s_title, 168);
    lv_obj_set_height(s_title, lv_font_get_line_height(F_CJK15) * 2 + 2);
    lv_obj_set_style_text_align(s_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(s_title, LV_ALIGN_CENTER, 0, -44);

    /* one line only: an artist name that wraps pushes the buttons about */
    s_artist = ui_label(s_page, F_CJK13, COL_TEXT_2, "");
    lv_obj_set_width(s_artist, 168);
    lv_obj_set_height(s_artist, lv_font_get_line_height(F_CJK13));
    lv_obj_set_style_text_align(s_artist, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_artist, LV_LABEL_LONG_DOT);
    lv_obj_align(s_artist, LV_ALIGN_CENTER, 0, -6);

    make_button(s_page, &ic_prev, -58, 52, "previous", &s_prev_icon);
    make_button(s_page, &ic_next, 58, 52, "next", &s_next_icon);
    lv_obj_t *play = make_button(s_page, &ic_play, 0, 64, "playpause", &s_play_icon);
    lv_obj_set_style_bg_color(play, lv_color_hex(0x0E2420), 0);
    lv_obj_set_style_border_color(play, ui_accent(), 0);
    lv_obj_set_style_border_width(play, 2, 0);
    lv_obj_set_style_shadow_color(play, ui_accent(), 0);
    lv_obj_set_style_shadow_width(play, 18, 0);
    lv_obj_set_style_shadow_opa(play, 60, 0);
    ui_theme_track(play, LV_STYLE_BORDER_COLOR, 0, 0);
    ui_theme_track(play, LV_STYLE_SHADOW_COLOR, 0, 0);

    s_times = ui_label(s_page, F_D12, COL_TEXT_2, "");
    lv_obj_align(s_times, LV_ALIGN_CENTER, 0, 80);
    return s_page;
}

/** Dim an unavailable previous / next button without re-invalidating it every poll. */
static void set_side_icons(int prev_opa, int next_opa)
{
    if (prev_opa != s_prev_opa) {
        s_prev_opa = prev_opa;
        lv_obj_set_style_image_opa(s_prev_icon, (lv_opa_t)prev_opa, 0);
    }
    if (next_opa != s_next_opa) {
        s_next_opa = next_opa;
        lv_obj_set_style_image_opa(s_next_icon, (lv_opa_t)next_opa, 0);
    }
}

void ui_music_update(const app_state_t *st)
{
    char buf[128];
    if (!st->media_available) {
        ui_label_set(s_title, "暂无音乐");
        ui_label_set(s_artist, "在电脑上开始播放");
        ui_label_set(s_times, "");
        if (s_playing_shown) {
            s_playing_shown = false;
            lv_image_set_src(s_play_icon, &ic_play);
        }
        lv_obj_add_flag(s_ring, LV_OBJ_FLAG_HIDDEN);
        s_ring_span = -1;
        set_side_icons(70, 70);
        if (!s_artist_dim) {
            s_artist_dim = true;
            lv_obj_set_style_text_color(s_artist, COL_TEXT_3, 0);
        }
        return;
    }
    if (s_artist_dim) {
        s_artist_dim = false;
        lv_obj_set_style_text_color(s_artist, COL_TEXT_2, 0);
    }

    ui_label_set(s_title, st->media_title[0] ? st->media_title : "暂无音乐");
    ui_ellipsize(buf, sizeof(buf), st->media_artist, F_CJK13, 190);
    ui_label_set(s_artist, buf);

    int pos = st->pos_ms;
    if (st->playing && st->media_sampled_ms > 0) {
        pos += (int)(now_ms() - st->media_sampled_ms);
    }
    if (st->dur_ms > 0 && pos > st->dur_ms) pos = st->dur_ms;
    char cur[16], total[16];
    ui_fmt_time(cur, sizeof(cur), pos);
    ui_fmt_time(total, sizeof(total), st->dur_ms);
    snprintf(buf, sizeof(buf), "%s / %s", cur, total);
    ui_label_set(s_times, buf);

    int span = 0;
    if (st->dur_ms > 0) span = (int)(360.0f * (float)pos / (float)st->dur_ms);
    if (span < 0) span = 0;
    if (span > 360) span = 360;

    /* The ring starts at 9 o'clock and runs clockwise the whole way round, so
     * a finished track is a closed circle. Only touch it when something moved:
     * the page is polled four times a second. */
    const lv_color_t accent = ui_accent();
    if (!lv_color_eq(accent, s_ring_colour)) {
        s_ring_colour = accent;
        lv_obj_set_style_arc_color(s_ring, accent, LV_PART_INDICATOR);
    }
    if (span != s_ring_span) {
        s_ring_span = span;
        if (span == 0) {
            lv_obj_add_flag(s_ring, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(s_ring, LV_OBJ_FLAG_HIDDEN);
            ui_ring_arc_set(s_ring, 0, span);
        }
    }

    if (s_playing_shown != st->playing) {
        s_playing_shown = st->playing;
        lv_image_set_src(s_play_icon, st->playing ? &ic_pause : &ic_play);
    }
    set_side_icons(st->can_prev ? 255 : 70, st->can_next ? 255 : 70);
}
