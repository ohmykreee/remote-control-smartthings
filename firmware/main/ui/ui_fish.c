#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "ui_icons.h"
#include "ui_ring.h"
#include "ui_theme.h"
#include "util.h"

static lv_obj_t *s_page;
static lv_obj_t *s_balance;
static lv_obj_t *s_spend;
static lv_obj_t *s_state_dot;
static lv_obj_t *s_state;
static lv_obj_t *s_ring;
static bool s_breathing;

typedef enum { FISH_IDLE, FISH_RUNNING, FISH_PENDING, FISH_ERROR } fish_state_t;

static fish_state_t fish_state_of(const app_state_t *st)
{
    if (st->session_error > 0) return FISH_ERROR;
    if (st->session_pending > 0) return FISH_PENDING;
    if (st->session_running > 0) return FISH_RUNNING;
    return FISH_IDLE;
}

lv_obj_t *ui_fish_create(lv_obj_t *parent)
{
    s_page = ui_page_create(parent);

    s_ring = ui_ring_arc(s_page, UI_RING_RADIUS, UI_RING_WIDTH, COL_OK, 255);
    ui_ring_arc_set(s_ring, 0, 360);
    /* idle has no ring at all; ui_fish_update() shows it when a session starts */
    lv_obj_add_flag(s_ring, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *head = ui_icon_row(s_page, 7);
    lv_obj_align(head, LV_ALIGN_CENTER, 0, -74);
    ui_image(head, &ic_whale, 28, COL_ACCENT, LV_OPA_COVER);
    ui_label(head, F_CJK15, COL_TEXT_2, "大肥鱼");

    s_balance = ui_label(s_page, F_D40, COL_TEXT, "--");
    lv_obj_align(s_balance, LV_ALIGN_CENTER, 0, -20);

    s_spend = ui_label(s_page, F_CJK13, COL_TEXT_2, "");
    lv_obj_align(s_spend, LV_ALIGN_CENTER, 0, 18);

    lv_obj_t *row = ui_icon_row(s_page, 8);
    lv_obj_align(row, LV_ALIGN_CENTER, 0, 54);
    s_state_dot = ui_ring_dot(row, 9, COL_TEXT_3);
    s_state = ui_label(row, F_CJK15, COL_TEXT_2, "空闲");
    return s_page;
}

void ui_fish_update(const app_state_t *st)
{
    char buf[128];

    if (st->account_ok && st->signed_in) {
        const bool compact = st->balance >= 1000.0;
        lv_obj_set_style_text_font(s_balance, compact ? F_D28 : F_D40, 0);
        snprintf(buf, sizeof(buf), "¥%.2f", st->balance);
        ui_label_set(s_balance, buf);
        lv_obj_set_style_text_color(s_balance, st->low_balance ? COL_WARN : COL_TEXT, 0);
    } else {
        lv_obj_set_style_text_font(s_balance, F_D28, 0);
        ui_label_set(s_balance, st->account_ok ? "未登录" : "--");
        lv_obj_set_style_text_color(s_balance, COL_TEXT_3, 0);
    }

    if (st->account_ok) {
        snprintf(buf, sizeof(buf), "今日 ¥%.2f", st->today_spend);
        ui_label_set(s_spend, buf);
    } else {
        ui_label_set(s_spend, "等待余额");
    }

    fish_state_t state = fish_state_of(st);
    lv_color_t color = COL_TEXT_3;
    switch (state) {
    case FISH_ERROR:
        color = COL_DANGER;
        ui_label_set(s_state, "会话异常");
        break;
    case FISH_PENDING:
        color = COL_WARN;
        snprintf(buf, sizeof(buf), "%d 个等待回答", st->session_pending);
        ui_label_set(s_state, buf);
        break;
    case FISH_RUNNING:
        color = COL_OK;
        snprintf(buf, sizeof(buf), "%d 个运行中", st->session_running);
        ui_label_set(s_state, buf);
        break;
    default:
        color = COL_TEXT_3;
        ui_label_set(s_state, st->session_count > 0 ? "空闲" : "暂无会话");
        break;
    }
    lv_obj_set_style_text_color(s_state, color, 0);
    lv_obj_set_style_bg_color(s_state_dot, color, 0);
    lv_obj_set_style_shadow_color(s_state_dot, color, 0);

    /* The ring only exists while something is happening: idle is a plain page,
     * running / waiting for an answer / error breathe around it. */
    if (state == FISH_IDLE) {
        lv_obj_add_flag(s_ring, LV_OBJ_FLAG_HIDDEN);
        if (s_breathing) {
            s_breathing = false;
            ui_ring_breathe(s_ring, false, color);
        }
        return;
    }
    lv_obj_remove_flag(s_ring, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_arc_color(s_ring, color, LV_PART_INDICATOR);
    if (!s_breathing) {
        s_breathing = true;
        ui_ring_breathe(s_ring, true, color);
    }
}
