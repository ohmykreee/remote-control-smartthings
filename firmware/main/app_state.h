/** Thread-safe model shared by the protocol client, portal and UI. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "config.h"

#define ST_DIRTY_ACCOUNT   (1u << 0)
#define ST_DIRTY_SESSIONS  (1u << 1)
#define ST_DIRTY_WEATHER   (1u << 2)
#define ST_DIRTY_MEDIA     (1u << 3)
#define ST_DIRTY_PERF      (1u << 4)
#define ST_DIRTY_LINK      (1u << 5)
#define ST_DIRTY_DEVICE    (1u << 6)
#define ST_DIRTY_THEME     (1u << 7)
#define ST_DIRTY_ALL       (0xFFu)

typedef struct {
    /* link */
    bool ws_connected;
    bool wifi_connected;
    bool portal_active;
    char host[CFG_HOST_MAX];
    uint16_t port;
    bool tls;
    char ip[20];
    int rssi;
    char note[64];
    uint32_t frames;
    int64_t connected_since_ms;

    /* account ("big fish") */
    bool account_ok;
    bool signed_in;
    bool low_balance;
    double balance;
    double today_spend;
    double window_spend;
    double low_threshold;
    char currency[8];
    char spend_window[24];

    /* sessions */
    int session_count;
    int session_running;
    int session_pending;
    int session_error;
    bool has_pending_question;
    char session_title[96];
    int64_t running_since_ms;

    /* weather */
    bool wx_ok;
    char city[40];
    float temp;
    float feels_like;
    float high;
    float low;
    float humidity;
    float wind;
    int code;
    int aqi;
    int aqi_level;
    char aqi_cat[16];
    bool is_day;
    char sunrise[8];
    char sunset[8];
    int64_t wx_updated_ms;

    /* media */
    bool media_available;
    bool playing;
    bool can_next;
    bool can_prev;
    bool can_playpause;
    char media_title[96];
    char media_artist[64];
    char media_app[24];
    int pos_ms;
    int dur_ms;
    int64_t media_sampled_ms;
    float volume;
    bool muted;

    /* performance */
    float cpu_usage;
    float mem_percent;
    float gpu_util;
    float vram_percent;
    uint64_t mem_used;
    uint64_t mem_total;
    uint64_t vram_used;
    uint64_t vram_total;
    int gpu_temp;
    char cpu_model[48];
    char gpu_name[48];
    int cores;

    /* local device */
    int batt_percent;
    float batt_volts;
    uint8_t rotation;
    bool time_valid;
    bool auto_rotate;
    uint8_t brightness;
    /* accent colour pushed by the console (`pageThemeColor`), 0 = default blue */
    uint32_t theme_color;
} app_state_t;

void app_state_init(void);
void app_state_lock(void);
void app_state_unlock(void);
app_state_t *app_state_mut(void);

/** Copy a consistent snapshot (safe from any task). */
void app_state_snapshot(app_state_t *out);

void app_state_mark_dirty(uint32_t flags);
uint32_t app_state_take_dirty(void);

void app_state_set_link(bool connected, const char *note);
