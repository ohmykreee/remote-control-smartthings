/**
 * First-run setup on a 240 px round panel.
 *
 * Four screens, all driven by net/provision.c:
 *   status   - scanning, joining, or a failure with retry
 *   list     - the networks the radio heard, strongest first
 *   keys     - a keyboard for the passphrase of the chosen network
 *   online   - the address to open from a phone, once joined
 *
 * The panel is small and round, so the keyboard is laid out by hand: key
 * widths are units of 19 px that add up to 199 px, the width the circle still
 * allows 56 px above and 30 px below its centre.
 */

#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "provision.h"
#include "ui_config.h"
#include "ui_icons.h"
#include "ui_theme.h"
#include "util.h"
#include "wifi_manager.h"

static const char *TAG = "ui-setup";

/* ---- keyboard geometry ---- */

#define KEY_UNIT 19
#define KEY_HEIGHT 20
#define KEY_GAP 1
#define ROW0_Y (-36)
#define ROW_PITCH 22

/* control keys: values no passphrase can contain */
#define KSHIFT '\x01'
#define KBACK '\x02'
#define KPAGE '\x03'
#define KSPACE '\x04'

static const char *const kRowsLower[4] = {"qwertyuiop", "asdfghjkl" "\x01", "\x02zxcvbnm", "\x03\x04@.-_"};
static const char *const kRowsUpper[4] = {"QWERTYUIOP", "ASDFGHJKL" "\x01", "\x02ZXCVBNM", "\x03\x04@.-_"};
static const char *const kRowsSym[4] = {"1234567890", "!@#$%^&*()", "-_=+/:;?" "\x02", "\x03\x04.,'\""};

static lv_obj_t *s_scr_status;
static lv_obj_t *s_scr_list;
static lv_obj_t *s_scr_keys;
static lv_obj_t *s_scr_online;

static lv_obj_t *s_status_spinner;
static lv_obj_t *s_status_icon;
static lv_obj_t *s_status_title;
static lv_obj_t *s_status_detail;
static lv_obj_t *s_status_retry;
static lv_obj_t *s_status_other;

static lv_obj_t *s_list_rows;

static lv_obj_t *s_key_ssid;
static lv_obj_t *s_key_pass;
static lv_obj_t *s_key_grid;
static lv_obj_t *s_key_join;
static lv_obj_t *s_key_join_label;

/** QR / address panel of the online screen (the shade has its own instance). */
static ui_config_t s_online_cfg;

static char s_pass[CFG_PASS_MAX];
static bool s_shift;
static bool s_sym;
static char s_kbd_ssid[33];

/** The code behind each key of the current page; the buttons point into this. */
static char s_codes[4][11];

static prov_phase_t s_phase_seen = (prov_phase_t)-1;
static uint32_t s_rev_seen;

/* ---- small helpers ---- */

static lv_obj_t *black_screen(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(scr);
    lv_obj_set_style_bg_color(scr, COL_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    return scr;
}

static lv_obj_t *rounded(lv_obj_t *parent, int w, int h, lv_color_t color, int radius)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_bg_color(obj, color, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

/** A key or button: rounded tile that darkens to the accent shade when held. */
static lv_obj_t *tile(lv_obj_t *parent, int w, int h)
{
    lv_obj_t *btn = rounded(parent, w, h, lv_color_hex(0x0D1917), 6);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(btn, COL_ACCENT_D, LV_STATE_PRESSED);
    return btn;
}

static lv_obj_t *centered_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *text)
{
    lv_obj_t *label = ui_label(parent, font, color, text);
    lv_obj_center(label);
    return label;
}

/** Signal strength as colour: the icon alone carries the number. */
static lv_color_t rssi_color(int rssi)
{
    if (rssi >= -55) return COL_ACCENT;
    if (rssi >= -68) return COL_TEXT;
    if (rssi >= -80) return COL_TEXT_2;
    return COL_TEXT_3;
}

/* ---- status screen ---- */

static void retry_cb(lv_event_t *e)
{
    (void)e;
    provision_retry();
}

static void rescan_cb(lv_event_t *e)
{
    (void)e;
    provision_rescan();
}

static void portal_cb(lv_event_t *e)
{
    (void)e;
    provision_portal_open();
}

static void build_status(void)
{
    s_scr_status = black_screen();

    s_status_spinner = lv_spinner_create(s_scr_status);
    lv_obj_remove_style_all(s_status_spinner);
    lv_obj_set_size(s_status_spinner, 54, 54);
    lv_obj_align(s_status_spinner, LV_ALIGN_CENTER, 0, -38);
    lv_obj_set_style_arc_width(s_status_spinner, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_status_spinner, 6, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_status_spinner, lv_color_hex(0x12211F), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_status_spinner, ui_accent(), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_status_spinner, true, LV_PART_INDICATOR);

    s_status_icon = ui_image(s_scr_status, &ic_wifi_off, 18, COL_WARN, LV_OPA_COVER);
    lv_obj_align(s_status_icon, LV_ALIGN_CENTER, 0, -38);
    lv_obj_add_flag(s_status_icon, LV_OBJ_FLAG_HIDDEN);

    s_status_title = ui_label(s_scr_status, F_CJK15, COL_TEXT, "");
    lv_obj_align(s_status_title, LV_ALIGN_CENTER, 0, 2);

    s_status_detail = ui_label(s_scr_status, F_CJK13, COL_TEXT_2, "");
    lv_obj_set_width(s_status_detail, 176);
    lv_label_set_long_mode(s_status_detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(s_status_detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_status_detail, LV_ALIGN_CENTER, 0, 28);

    s_status_retry = tile(s_scr_status, 78, 28);
    lv_obj_set_style_bg_color(s_status_retry, ui_accent(), 0);
    centered_label(s_status_retry, F_CJK15, COL_BG, "重试");
    lv_obj_align(s_status_retry, LV_ALIGN_CENTER, -45, 68);
    lv_obj_add_event_cb(s_status_retry, retry_cb, LV_EVENT_CLICKED, NULL);

    s_status_other = tile(s_scr_status, 86, 28);
    centered_label(s_status_other, F_CJK15, COL_TEXT_2, "换一个");
    lv_obj_align(s_status_other, LV_ALIGN_CENTER, 41, 68);
    lv_obj_add_event_cb(s_status_other, rescan_cb, LV_EVENT_CLICKED, NULL);
}

static void status_show(bool busy, const char *title, const char *detail, bool retry, bool other)
{
    if (busy) {
        lv_obj_remove_flag(s_status_spinner, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_status_icon, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_status_spinner, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_status_icon, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(s_status_title, title ? title : "");
    lv_obj_set_style_text_color(s_status_title, busy ? COL_TEXT : COL_WARN, 0);
    lv_label_set_text(s_status_detail, detail ? detail : "");
    if (retry) lv_obj_remove_flag(s_status_retry, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_status_retry, LV_OBJ_FLAG_HIDDEN);
    if (other) lv_obj_remove_flag(s_status_other, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_status_other, LV_OBJ_FLAG_HIDDEN);
}

/* ---- list screen ---- */

static void ap_clicked(lv_event_t *e)
{
    const int index = (int)(intptr_t)lv_event_get_user_data(e);
    provision_select(index);
}

static void build_list(void)
{
    s_scr_list = black_screen();

    lv_obj_t *head = ui_icon_row(s_scr_list, 7);
    ui_image(head, &ic_wifi, 18, ui_accent(), LV_OPA_COVER);
    ui_label(head, F_D16, ui_accent(), "Wi-Fi");
    lv_obj_align(head, LV_ALIGN_CENTER, 0, -96);

    s_list_rows = lv_obj_create(s_scr_list);
    lv_obj_remove_style_all(s_list_rows);
    lv_obj_set_size(s_list_rows, 192, 136);
    lv_obj_align(s_list_rows, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_flex_flow(s_list_rows, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_list_rows, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(s_list_rows, 4, 0);
    lv_obj_set_style_pad_all(s_list_rows, 0, 0);
    lv_obj_set_scroll_dir(s_list_rows, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_list_rows, LV_SCROLLBAR_MODE_OFF);

    /* two actions under the list: scan again, or bring up our own access point
     * and jump straight to the QR page (the way in when the router cannot be
     * reached from inside the case) */
    lv_obj_t *refresh = tile(s_scr_list, 70, 22);
    lv_obj_t *row = ui_icon_row(refresh, 5);
    ui_image(row, &ic_refresh, 14, COL_TEXT_2, LV_OPA_COVER);
    ui_label(row, F_CJK13, COL_TEXT_2, "扫描");
    lv_obj_center(row);
    lv_obj_align(refresh, LV_ALIGN_CENTER, -38, 84);
    lv_obj_add_event_cb(refresh, rescan_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *hotspot = tile(s_scr_list, 70, 22);
    lv_obj_t *hotspot_row = ui_icon_row(hotspot, 5);
    ui_image(hotspot_row, &ic_wifi, 16, COL_TEXT_2, LV_OPA_COVER);
    ui_label(hotspot_row, F_CJK13, COL_TEXT_2, "热点");
    lv_obj_center(hotspot_row);
    lv_obj_align(hotspot, LV_ALIGN_CENTER, 38, 84);
    lv_obj_add_event_cb(hotspot, portal_cb, LV_EVENT_CLICKED, NULL);
}

static void list_rebuild(const prov_view_t *v)
{
    lv_obj_clean(s_list_rows);
    for (int i = 0; i < v->count; i++) {
        const wifi_ap_record_t *ap = provision_ap(i);
        if (!ap) break;
        lv_obj_t *row = rounded(s_list_rows, 188, 42, lv_color_hex(0x0A1312), 12);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(row, COL_ACCENT_D, LV_STATE_PRESSED);

        lv_obj_t *icon = ui_image(row, ui_wifi_icon(ap->rssi), 20, rssi_color(ap->rssi), LV_OPA_COVER);
        lv_obj_set_pos(icon, 10, 11);

        char name_text[40];
        ui_ellipsize(name_text, sizeof(name_text), (const char *)ap->ssid, F_D16, 116);
        lv_obj_t *name = ui_label(row, F_D16, COL_TEXT, name_text);
        lv_obj_set_pos(name, 40, 11);
        lv_obj_set_width(name, 118);
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);

        if (ap->authmode != WIFI_AUTH_OPEN) {
            lv_obj_t *lock = ui_image(row, &ic_lock, 16, COL_TEXT_3, LV_OPA_COVER);
            lv_obj_align(lock, LV_ALIGN_RIGHT_MID, -10, 0);
        }
        lv_obj_add_event_cb(row, ap_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
}

/* ---- keyboard screen ---- */

/* One widget per key slot, built once: changing the layout only rewrites the
 * labels and the geometry. Rebuilding the grid on every tap -- deleting the
 * button inside its own click callback and creating forty objects again --
 * used to wedge the panel, and made every keystroke a heap round-trip. */
#define KEYS_PER_ROW 10

static lv_obj_t *s_key_btn[4][KEYS_PER_ROW];
static lv_obj_t *s_key_txt[4][KEYS_PER_ROW];
static lv_obj_t *s_key_img[4][KEYS_PER_ROW];
static bool s_keys_built;

static int key_units(char code)
{
    if (code == KPAGE) return 2;
    if (code == KSPACE) return 4;
    if (code == KBACK) return 2;
    return 1;
}

static void key_append(char code)
{
    const size_t len = strlen(s_pass);
    if (len + 1 >= sizeof(s_pass)) return;
    s_pass[len] = code;
    s_pass[len + 1] = '\0';
}

static void update_password_label(void)
{
    if (!s_key_pass) return;
    if (!s_pass[0]) {
        lv_label_set_text(s_key_pass, "输入密码");
        lv_obj_set_style_text_color(s_key_pass, COL_TEXT_3, 0);
        lv_obj_set_style_text_font(s_key_pass, F_CJK13, 0);
        return;
    }
    /* the tail is where the next character goes, so that is what stays in view */
    const lv_font_t *font = F_D16;
    const char *from = s_pass;
    for (;;) {
        lv_point_t size = {0, 0};
        lv_text_get_size(&size, from, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (size.x <= 178 || strlen(from) <= 1) break;
        from++;
    }
    lv_label_set_text(s_key_pass, from);
    lv_obj_set_style_text_color(s_key_pass, ui_accent(), 0);
    lv_obj_set_style_text_font(s_key_pass, font, 0);
}

static void join_update(void)
{
    if (!s_key_join) return;
    const bool ready = strlen(s_pass) >= 8;
    lv_obj_set_style_bg_color(s_key_join, ready ? ui_accent() : lv_color_hex(0x12211F), 0);
    lv_obj_set_style_text_color(s_key_join_label, ready ? COL_BG : COL_TEXT_3, 0);
}

static void key_text(int row, int slot, const char *text, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *label = s_key_txt[row][slot];
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color, 0);
    lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_key_img[row][slot], LV_OBJ_FLAG_HIDDEN);
}

static void key_symbol(int row, int slot, const void *icon, lv_color_t color)
{
    lv_obj_t *img = s_key_img[row][slot];
    lv_image_set_src(img, icon);
    lv_obj_set_style_image_recolor(img, color, 0);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_key_txt[row][slot], LV_OBJ_FLAG_HIDDEN);
}

/** Lay the current mode's rows out over the prebuilt key slots. */
static void keys_layout(void)
{
    if (!s_key_grid || !s_keys_built) return;
    const char *const *rows = s_sym ? kRowsSym : (s_shift ? kRowsUpper : kRowsLower);

    for (int r = 0; r < 4; r++) {
        const char *p = rows[r];
        int width = 0;
        int n = 0;
        for (const char *k = p; *k && n < KEYS_PER_ROW; k++) {
            const int u = key_units(*k);
            width += u * KEY_UNIT + (u - 1) * KEY_GAP + KEY_GAP;
            n++;
        }
        width -= KEY_GAP;
        int x = -width / 2;
        const int y = ROW0_Y + r * ROW_PITCH;

        int slot = 0;
        for (const char *k = p; *k && slot < KEYS_PER_ROW; k++, slot++) {
            const char code = *k;
            const int u = key_units(code);
            const int w = u * KEY_UNIT + (u - 1) * KEY_GAP;
            lv_obj_t *btn = s_key_btn[r][slot];
            s_codes[r][slot] = code;
            lv_obj_remove_flag(btn, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_size(btn, w, KEY_HEIGHT);
            lv_obj_align(btn, LV_ALIGN_CENTER, x + w / 2, y);
            lv_obj_set_style_bg_color(btn, lv_color_hex(0x0D1917), 0);

            if (code == KSHIFT) {
                if (s_shift) lv_obj_set_style_bg_color(btn, ui_accent(), 0);
                key_symbol(r, slot, &ic_up, s_shift ? COL_BG : COL_TEXT);
            } else if (code == KBACK) {
                key_symbol(r, slot, &ic_delete, COL_TEXT);
            } else if (code == KPAGE) {
                key_text(r, slot, s_sym ? "ABC" : "123", F_D12, COL_TEXT_2);
            } else if (code == KSPACE) {
                key_text(r, slot, "空格", F_CJK13, COL_TEXT_3);
            } else {
                char label[2] = {code, '\0'};
                key_text(r, slot, label, F_D12, COL_TEXT);
            }
            x += w + KEY_GAP;
        }
        for (; slot < KEYS_PER_ROW; slot++) {
            lv_obj_add_flag(s_key_btn[r][slot], LV_OBJ_FLAG_HIDDEN);
        }
    }
    update_password_label();
    join_update();
}

static void key_press(char code)
{
    const size_t len = strlen(s_pass);
    switch (code) {
    case KSHIFT:
        s_shift = !s_shift;
        keys_layout();
        return;
    case KBACK:
        if (len) s_pass[len - 1] = '\0';
        update_password_label();
        join_update();
        return;
    case KPAGE:
        s_sym = !s_sym;
        keys_layout();
        return;
    case KSPACE:
        key_append(' ');
        break;
    default:
        key_append(code);
        break;
    }
    update_password_label();
    join_update();
}

static void key_event(lv_event_t *e)
{
    const char *code = (const char *)lv_event_get_user_data(e);
    if (code) key_press(*code);
}

/**
 * Create the forty key widgets and lay them out. Kept on demand: the keys are
 * 120 objects (~12 KB of internal RAM) that do nothing once the join has been
 * submitted, and the WebSocket client needs a free 8 KB block right after.
 */
static void keys_build(void)
{
    if (!s_key_grid || s_keys_built) return;
    for (int r = 0; r < 4; r++) {
        for (int slot = 0; slot < KEYS_PER_ROW; slot++) {
            lv_obj_t *btn = tile(s_key_grid, KEY_UNIT, KEY_HEIGHT);
            lv_obj_add_event_cb(btn, key_event, LV_EVENT_CLICKED, &s_codes[r][slot]);
            lv_obj_t *txt = centered_label(btn, F_D12, COL_TEXT, "");
            lv_obj_t *img = ui_image(btn, &ic_up, 14, COL_TEXT, LV_OPA_COVER);
            lv_obj_center(img);
            lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
            s_key_btn[r][slot] = btn;
            s_key_txt[r][slot] = txt;
            s_key_img[r][slot] = img;
        }
    }
    s_keys_built = true;
    keys_layout();
}

/** Drop the keys again: the keyboard is only on screen while a password is
 *  being typed, and its widgets are the largest chunk of idle UI memory. */
static void keys_free(void)
{
    if (!s_keys_built || !s_key_grid) return;
    lv_obj_clean(s_key_grid);
    for (int r = 0; r < 4; r++) {
        for (int slot = 0; slot < KEYS_PER_ROW; slot++) {
            s_key_btn[r][slot] = NULL;
            s_key_txt[r][slot] = NULL;
            s_key_img[r][slot] = NULL;
        }
    }
    s_keys_built = false;
}

static void back_cb(lv_event_t *e)
{
    (void)e;
    provision_cancel();
}

static void join_cb(lv_event_t *e)
{
    (void)e;
    provision_submit(s_pass);
}

static void build_keys(void)
{
    s_scr_keys = black_screen();

    s_key_ssid = ui_label(s_scr_keys, F_CJK13, COL_TEXT_2, "");
    lv_obj_set_width(s_key_ssid, 150);
    lv_label_set_long_mode(s_key_ssid, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(s_key_ssid, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_key_ssid, LV_ALIGN_CENTER, 0, -98);

    s_key_pass = ui_label(s_scr_keys, F_CJK13, COL_TEXT_3, "输入密码");
    lv_obj_set_width(s_key_pass, 184);
    lv_obj_set_style_text_align(s_key_pass, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_key_pass, LV_ALIGN_CENTER, 0, -78);

    s_key_grid = lv_obj_create(s_scr_keys);
    lv_obj_remove_style_all(s_key_grid);
    lv_obj_set_size(s_key_grid, 210, 100);
    lv_obj_align(s_key_grid, LV_ALIGN_CENTER, 0, -10);
    lv_obj_remove_flag(s_key_grid, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(s_key_grid, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *back = tile(s_scr_keys, 60, 28);
    centered_label(back, F_CJK15, COL_TEXT_2, "返回");
    lv_obj_align(back, LV_ALIGN_CENTER, -52, 52);
    lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, NULL);

    s_key_join = tile(s_scr_keys, 92, 28);
    s_key_join_label = centered_label(s_key_join, F_CJK15, COL_TEXT_3, "连接");
    lv_obj_align(s_key_join, LV_ALIGN_CENTER, 28, 52);
    lv_obj_add_event_cb(s_key_join, join_cb, LV_EVENT_CLICKED, NULL);
}

/* ---- online screen (the same QR panel the shade shows) ---- */

static void config_tap_cb(lv_event_t *e)
{
    (void)e;
    provision_close();
    ui_show_main();
}

static void wifi_link_cb(void)
{
    provision_open();
}

static void build_online(void)
{
    s_scr_online = black_screen();

    lv_obj_t *tap = rounded(s_scr_online, UI_W, UI_H, COL_BG, 0);
    lv_obj_set_style_bg_opa(tap, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(tap, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(tap, config_tap_cb, LV_EVENT_CLICKED, NULL);

    static const ui_config_layout_t layout = {
        .title_y = -98,
        .ip_y = -74,
        .qr_y = -12,
        .qr_size = 88,
        .hint_y = 44,
        .switch_y = 66,
        .link_y = 92,
        .wifi_cb = wifi_link_cb,
    };
    ui_config_build(&s_online_cfg, s_scr_online, &layout);
}

/* ---- public ---- */

lv_obj_t *ui_setup_init(void)
{
    build_status();
    build_list();
    build_keys();
    build_online();
    s_phase_seen = (prov_phase_t)-1;
    return s_scr_status;
}

lv_obj_t *ui_setup_screen(void)
{
    prov_view_t v;
    provision_view(&v);
    switch (v.phase) {
    case PROV_LIST: return s_scr_list;
    case PROV_KEYBOARD: return s_scr_keys;
    case PROV_ONLINE: return s_scr_online;
    default: return s_scr_status;
    }
}

static void refresh(const prov_view_t *v)
{
    if (v->phase != PROV_KEYBOARD) keys_free();
    switch (v->phase) {
    case PROV_SCANNING:
        status_show(true, "正在扫描", "附近可用的 Wi-Fi", false, false);
        break;
    case PROV_CONNECTING:
        status_show(true, "正在连接", v->target, false, false);
        break;
    case PROV_FAILED:
        status_show(false, v->target[0] ? "连接失败" : "没有网络", v->error, v->retry_ok, true);
        break;
    case PROV_LIST:
        list_rebuild(v);
        break;
    case PROV_KEYBOARD:
        if (strcmp(s_kbd_ssid, v->target) != 0) {
            snprintf(s_kbd_ssid, sizeof(s_kbd_ssid), "%s", v->target);
            s_pass[0] = '\0';
            s_shift = false;
            s_sym = false;
        }
        keys_build();
        keys_layout();
        lv_label_set_text(s_key_ssid, v->target);
        join_update();
        break;
    case PROV_ONLINE:
        ui_config_refresh(&s_online_cfg);
        break;
    default:
        break;
    }
}

void ui_setup_preview_text(const char *text)
{
    snprintf(s_pass, sizeof(s_pass), "%s", text ? text : "");
    keys_build();
    keys_layout();
}

void ui_setup_poll(bool setup_active)
{
    if (!setup_active) {
        s_rev_seen = 0;
        s_phase_seen = (prov_phase_t)-1;
        return;
    }
    prov_view_t v;
    provision_view(&v);
    const bool phase_changed = v.phase != s_phase_seen;
    if (!phase_changed && v.revision == s_rev_seen) return;
    s_phase_seen = v.phase;
    s_rev_seen = v.revision;

    lv_obj_t *want = ui_setup_screen();
    if (lv_screen_active() != want) {
        lv_screen_load(want);
        ESP_LOGI(TAG, "screen %d", (int)v.phase);
    }
    refresh(&v);
}
