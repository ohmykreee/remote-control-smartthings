/**
 * dsh-remote-control WebSocket client.
 *
 * Speaks the LAN protocol documented in the plugin's docs/dev/protocol.md:
 *   - wss://host:port/ws?token=...   (self-signed certs are accepted)
 *   - host pushes full snapshots: welcome, overview, sessions, account,
 *     weather, media, performance, token, error
 *   - client sends {"type":"action","action":...} for media control
 *
 * Frames we do not render (notifications with base64 avatars, quick Q&A) are
 * discarded before JSON parsing to keep memory use flat.
 */

#include "dsh_client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_state.h"
#include "cJSON.h"
#include "config.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "timekeeper.h"
#include "util.h"

static const char *TAG = "dsh";

#define RX_CAPACITY (260 * 1024)

static esp_websocket_client_handle_t s_client;
static char s_uri[768];
static char *s_rx;        /**< reassembly buffer, written from the event task */
static char *s_frame;     /**< handed to the parser task, one frame at a time */
static QueueHandle_t s_frames;
static bool s_parser_started;
static size_t s_rx_len;
static size_t s_rx_expect;
static bool s_running;

/* ---------------- small JSON helpers ---------------- */

static cJSON *jobj(cJSON *parent, const char *key)
{
    return parent ? cJSON_GetObjectItemCaseSensitive(parent, key) : NULL;
}

static double jnum(cJSON *parent, const char *key, double fallback)
{
    cJSON *v = jobj(parent, key);
    return (v && cJSON_IsNumber(v)) ? v->valuedouble : fallback;
}

static int jint(cJSON *parent, const char *key, int fallback)
{
    return (int)jnum(parent, key, fallback);
}

static bool jbool(cJSON *parent, const char *key, bool fallback)
{
    cJSON *v = jobj(parent, key);
    if (!v) return fallback;
    if (cJSON_IsBool(v)) return cJSON_IsTrue(v);
    if (cJSON_IsNumber(v)) return v->valueint != 0;
    return fallback;
}

static void jstr(cJSON *parent, const char *key, char *dst, size_t size)
{
    if (!dst || size == 0) return;
    cJSON *v = jobj(parent, key);
    if (v && cJSON_IsString(v) && v->valuestring) {
        utf8_copy(dst, size, v->valuestring);
    } else {
        dst[0] = '\0';
    }
}

/* ---------------- JSON key stripper ---------------- */

static const char *skip_ws(const char *p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++;
    return p;
}

static const char *skip_string(const char *p, const char *end)
{
    if (p >= end || *p != '"') return p;
    p++;
    while (p < end) {
        if (*p == '\\') {
            p += 2;
            continue;
        }
        if (*p == '"') return p + 1;
        p++;
    }
    return end;
}

static const char *skip_value(const char *p, const char *end)
{
    p = skip_ws(p, end);
    if (p >= end) return end;
    if (*p == '"') return skip_string(p, end);
    if (*p == '{' || *p == '[') {
        int depth = 0;
        while (p < end) {
            const char c = *p;
            if (c == '"') {
                p = skip_string(p, end);
                continue;
            }
            if (c == '{' || c == '[') depth++;
            else if (c == '}' || c == ']') {
                depth--;
                p++;
                if (depth <= 0) return p;
                continue;
            }
            p++;
        }
        return end;
    }
    while (p < end && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n' && *p != '\r' && *p != '\t') p++;
    return p;
}

static bool key_should_strip(const char *key_start, const char *key_end, const char *const *keys, size_t nkeys)
{
    const size_t len = (size_t)(key_end - key_start);
    for (size_t i = 0; i < nkeys; i++) {
        const size_t klen = strlen(keys[i]);
        if (len == klen + 2 && memcmp(key_start + 1, keys[i], klen) == 0) return true;
    }
    return false;
}

/** Copy an object (recursively) while dropping the given member keys. */
static char *strip_object(char *o, const char *p, const char *end, const char *const *keys, size_t nkeys,
                          const char **next)
{
    *o++ = '{';
    p++;
    bool first = true;
    for (;;) {
        p = skip_ws(p, end);
        if (p >= end) {
            *o++ = '}';
            *o = '\0';
            *next = end;
            return o;
        }
        if (*p == '}') {
            p++;
            *o++ = '}';
            *o = '\0';
            *next = p;
            return o;
        }
        if (*p == ',') {
            p++;
            continue;
        }
        if (*p != '"') {
            *o++ = '}';
            *o = '\0';
            *next = end;
            return o;
        }
        const char *kstart = p;
        const char *kend = skip_string(p, end);
        if (kend >= end) break;
        const bool strip = key_should_strip(kstart, kend, keys, nkeys);
        p = skip_ws(kend, end);
        if (p < end && *p == ':') p++;
        const char *vstart = skip_ws(p, end);
        if (!strip) {
            if (!first) *o++ = ',';
            first = false;
            const size_t klen = (size_t)(kend - kstart);
            memcpy(o, kstart, klen);
            o += klen;
            *o++ = ':';
            if (vstart < end && *vstart == '{') {
                o = strip_object(o, vstart, end, keys, nkeys, &p);
            } else {
                const char *vend = skip_value(vstart, end);
                memcpy(o, vstart, (size_t)(vend - vstart));
                o += (size_t)(vend - vstart);
                p = vend;
            }
        } else {
            p = skip_value(vstart, end);
        }
        p = skip_ws(p, end);
        if (p < end && *p == ',') {
            p++;
            continue;
        }
    }
    *o++ = '}';
    *o = '\0';
    *next = p;
    return o;
}

static char *json_strip(const char *json, size_t len, const char *const *keys, size_t nkeys)
{
    char *out = malloc(len + 2);
    if (!out) return NULL;
    const char *p = skip_ws(json, json + len);
    if (p >= json + len || *p != '{') {
        free(out);
        return NULL;
    }
    const char *next = NULL;
    strip_object(out, p, json + len, keys, nkeys, &next);
    return out;
}

/* ---------------- state application ---------------- */

static void apply_sessions(cJSON *sessions)
{
    app_state_lock();
    app_state_t *st = app_state_mut();
    int total = 0, running = 0, pending = 0, errors = 0;
    char active_title[96] = {0};
    char run_title[96] = {0};
    bool has_question = false;
    int64_t running_since = 0;

    cJSON *item = NULL;
    cJSON_ArrayForEach(item, sessions) {
        const bool sub = jbool(item, "isSubagent", false);
        const char *status = "";
        cJSON *sv = jobj(item, "status");
        if (sv && cJSON_IsString(sv)) status = sv->valuestring ? sv->valuestring : "";
        const bool is_running = strcmp(status, "running") == 0;
        const bool is_error = strcmp(status, "error") == 0;
        cJSON *pending_obj = jobj(item, "pending");
        const bool is_pending = pending_obj && cJSON_IsObject(pending_obj) &&
                                (jobj(pending_obj, "question") || jobj(pending_obj, "kind"));
        total++;
        if (is_pending) {
            pending++;
            has_question = true;
        } else if (is_running) {
            running++;
            if (!sub && run_title[0] == '\0') jstr(item, "title", run_title, sizeof(run_title));
            if (jnum(item, "runningSince", 0) > 0) running_since = (int64_t)jnum(item, "runningSince", 0);
        }
        if (is_error) errors++;
        if (!sub && active_title[0] == '\0') jstr(item, "title", active_title, sizeof(active_title));
    }

    st->session_count = total;
    st->session_running = running;
    st->session_pending = pending;
    st->session_error = errors;
    st->has_pending_question = has_question;
    utf8_copy(st->session_title, sizeof(st->session_title), run_title[0] ? run_title : active_title);
    st->running_since_ms = running_since;
    app_state_unlock();
    app_state_mark_dirty(ST_DIRTY_SESSIONS);
}

static void apply_account(cJSON *data)
{
    if (!data || !cJSON_IsObject(data)) return;
    app_state_lock();
    app_state_t *st = app_state_mut();
    st->account_ok = jbool(data, "available", false);
    st->signed_in = jbool(data, "signedIn", false);
    st->low_balance = jbool(data, "lowBalance", false);
    st->low_threshold = jnum(data, "lowThreshold", 0);

    cJSON *balance = jobj(data, "balance");
    if (balance && cJSON_IsObject(balance)) {
        st->balance = jnum(balance, "balance", 0);
        jstr(balance, "currency", st->currency, sizeof(st->currency));
    }
    cJSON *usage = jobj(data, "usage");
    if (usage && cJSON_IsObject(usage)) {
        st->today_spend = jnum(usage, "today", 0);
        st->window_spend = jnum(usage, "spend", 0);
        jstr(usage, "spendLabel", st->spend_window, sizeof(st->spend_window));
        char currency[8];
        jstr(usage, "currency", currency, sizeof(currency));
        if (currency[0] && st->currency[0] == '\0') utf8_copy(st->currency, sizeof(st->currency), currency);
    }
    app_state_unlock();
    app_state_mark_dirty(ST_DIRTY_ACCOUNT);
}

static void iso_hm(char *dst, size_t size, const char *iso)
{
    if (!dst || size == 0) return;
    dst[0] = '\0';
    if (!iso) return;
    const char *p = strchr(iso, 'T');
    if (!p || strlen(p) < 6) return;
    memcpy(dst, p + 1, 5);
    dst[5] = '\0';
}

static void apply_weather(cJSON *data)
{
    if (!data || !cJSON_IsObject(data)) return;
    app_state_lock();
    app_state_t *st = app_state_mut();
    st->wx_ok = jbool(data, "ok", false);
    cJSON *loc = jobj(data, "location");
    jstr(loc, "name", st->city, sizeof(st->city));
    cJSON *cur = jobj(data, "current");
    if (cur) {
        st->temp = (float)jnum(cur, "temperature", 0);
        st->feels_like = (float)jnum(cur, "feelsLike", 0);
        st->humidity = (float)jnum(cur, "humidity", 0);
        st->wind = (float)jnum(cur, "windSpeed", 0);
        st->code = jint(cur, "code", 0);
        st->is_day = jbool(cur, "isDay", true);
        const char *time_iso = NULL;
        cJSON *tv = jobj(cur, "time");
        if (tv && cJSON_IsString(tv)) time_iso = tv->valuestring;
        if (time_iso && !timekeeper_valid()) timekeeper_set_from_iso(time_iso);
    }
    cJSON *daily = jobj(data, "daily");
    if (daily) {
        st->high = (float)jnum(daily, "high", 0);
        st->low = (float)jnum(daily, "low", 0);
        const char *iso = NULL;
        cJSON *v = jobj(daily, "sunrise");
        if (v && cJSON_IsString(v)) iso = v->valuestring;
        iso_hm(st->sunrise, sizeof(st->sunrise), iso);
        v = jobj(daily, "sunset");
        iso = (v && cJSON_IsString(v)) ? v->valuestring : NULL;
        iso_hm(st->sunset, sizeof(st->sunset), iso);
    }
    cJSON *aqi = jobj(data, "airQuality");
    if (aqi && cJSON_IsObject(aqi)) {
        st->aqi = jint(aqi, "aqi", 0);
        st->aqi_level = jint(aqi, "level", 0);
        jstr(aqi, "category", st->aqi_cat, sizeof(st->aqi_cat));
    }
    st->wx_updated_ms = now_ms();
    app_state_unlock();
    app_state_mark_dirty(ST_DIRTY_WEATHER);
}

static void apply_performance(cJSON *data)
{
    if (!data || !cJSON_IsObject(data)) return;
    app_state_lock();
    app_state_t *st = app_state_mut();
    cJSON *cpu = jobj(data, "cpu");
    if (cpu) {
        st->cpu_usage = (float)jnum(cpu, "usage", 0);
        st->cores = jint(cpu, "cores", 0);
        jstr(cpu, "model", st->cpu_model, sizeof(st->cpu_model));
    }
    cJSON *mem = jobj(data, "memory");
    if (mem) {
        st->mem_percent = (float)jnum(mem, "percent", 0);
        st->mem_used = (uint64_t)jnum(mem, "used", 0);
        st->mem_total = (uint64_t)jnum(mem, "total", 0);
    }
    cJSON *gpu = jobj(data, "gpu");
    if (gpu) {
        st->gpu_util = (float)jnum(gpu, "utilization", 0);
        st->vram_percent = (float)jnum(gpu, "memoryPercent", 0);
        st->vram_used = (uint64_t)jnum(gpu, "memoryUsed", 0);
        st->vram_total = (uint64_t)jnum(gpu, "memoryTotal", 0);
        jstr(gpu, "name", st->gpu_name, sizeof(st->gpu_name));
    }
    cJSON *temps = jobj(data, "temperatures");
    if (temps && cJSON_IsArray(temps) && st->gpu_name[0]) {
        cJSON *t = NULL;
        cJSON_ArrayForEach(t, temps) {
            char name[48];
            jstr(t, "name", name, sizeof(name));
            if (strstr(name, st->gpu_name) || strstr(name, "GPU")) {
                st->gpu_temp = jint(t, "celsius", 0);
                break;
            }
        }
        if (st->gpu_temp == 0) {
            cJSON *first = cJSON_GetArrayItem(temps, 0);
            st->gpu_temp = jint(first, "celsius", 0);
        }
    }
    app_state_unlock();
    app_state_mark_dirty(ST_DIRTY_PERF);
}

static void apply_media(cJSON *data)
{
    if (!data || !cJSON_IsObject(data)) return;
    app_state_lock();
    app_state_t *st = app_state_mut();
    cJSON *wrap = jobj(data, "media");
    cJSON *media = wrap ? jobj(wrap, "media") : NULL;
    const bool available = media && cJSON_IsObject(media);
    st->media_available = available;
    if (available) {
        jstr(media, "title", st->media_title, sizeof(st->media_title));
        jstr(media, "artist", st->media_artist, sizeof(st->media_artist));
        jstr(media, "appName", st->media_app, sizeof(st->media_app));
        if (st->media_title[0] == '\0') utf8_copy(st->media_title, sizeof(st->media_title), st->media_app);
        char status[24] = {0};
        jstr(media, "playbackStatus", status, sizeof(status));
        st->playing = strcasecmp(status, "playing") == 0;
        /* startTime / endTime / position are seconds in the protocol; the
         * renderer works in milliseconds (and extrapolates between frames). */
        const double start = jnum(media, "startTime", 0);
        const double end = jnum(media, "endTime", 0);
        const double pos = jnum(media, "position", 0);
        st->dur_ms = (int)((end - start > 0 ? end - start : 0) * 1000.0);
        const double rel = pos - start;
        st->pos_ms = (int)((rel > 0 ? rel : 0) * 1000.0);
        if (st->pos_ms > st->dur_ms && st->dur_ms > 0) st->pos_ms = st->dur_ms;
        st->can_next = jbool(media, "canNext", true);
        st->can_prev = jbool(media, "canPrevious", true);
        st->can_playpause = jbool(media, "canPlayPause", true);
        st->media_sampled_ms = now_ms();
    } else {
        st->playing = false;
        st->can_next = st->can_prev = st->can_playpause = false;
    }
    cJSON *vol = jobj(data, "volume");
    if (vol) {
        st->volume = (float)jnum(vol, "volume", 0);
        st->muted = jbool(vol, "muted", false);
    }
    app_state_unlock();
    app_state_mark_dirty(ST_DIRTY_MEDIA);
}

static void apply_settings(cJSON *settings)
{
    if (!settings || !cJSON_IsObject(settings)) return;
    char color[16] = {0};
    jstr(settings, "pageThemeColor", color, sizeof(color));
    uint32_t rgb = 0;
    if (color[0] == '#') {
        unsigned int v = 0;
        if (sscanf(color + 1, "%x", &v) == 1 && strlen(color) == 7) rgb = v & 0xFFFFFF;
    }
    app_state_lock();
    app_state_t *st = app_state_mut();
    if (st->theme_color != rgb) {
        st->theme_color = rgb;
        app_state_unlock();
        app_state_mark_dirty(ST_DIRTY_THEME);
        ESP_LOGI(TAG, "theme colour %s", rgb ? color : "(default)");
        return;
    }
    app_state_unlock();
}

static void apply_overview(cJSON *root)
{
    cJSON *data = jobj(root, "data");
    if (!data) return;
    cJSON *sessions = jobj(data, "sessions");
    if (sessions && cJSON_IsArray(sessions)) apply_sessions(sessions);
    apply_weather(jobj(data, "weather"));
    apply_account(jobj(data, "account"));
    apply_performance(jobj(data, "performance"));
    apply_settings(jobj(data, "settings"));
}

/* ---------------- frame dispatch ---------------- */

static void dispatch_frame(const char *json, size_t len)
{
    const char *t = strstr(json, "\"type\":\"");
    if (!t) return;
    t += 8;
    const char *te = strchr(t, '"');
    if (!te) return;
    const size_t tlen = (size_t)(te - t);

    app_state_lock();
    app_state_mut()->frames++;
    app_state_unlock();
    app_state_mark_dirty(ST_DIRTY_LINK);

    if (tlen == 11 && memcmp(t, "performance", 11) == 0) {
        cJSON *root = cJSON_ParseWithLength(json, len);
        if (root) {
            apply_performance(jobj(root, "data"));
            cJSON_Delete(root);
        }
        return;
    }
    if (tlen == 7 && memcmp(t, "weather", 7) == 0) {
        cJSON *root = cJSON_ParseWithLength(json, len);
        if (root) {
            apply_weather(jobj(root, "data"));
            cJSON_Delete(root);
        }
        return;
    }
    if (tlen == 7 && memcmp(t, "account", 7) == 0) {
        cJSON *root = cJSON_ParseWithLength(json, len);
        if (root) {
            apply_account(jobj(root, "data"));
            cJSON_Delete(root);
        }
        return;
    }
    if (tlen == 8 && memcmp(t, "sessions", 8) == 0) {
        cJSON *root = cJSON_ParseWithLength(json, len);
        if (root) {
            apply_sessions(jobj(root, "data"));
            cJSON_Delete(root);
        }
        return;
    }
    if (tlen == 5 && memcmp(t, "media", 5) == 0) {
        static const char *const strip[] = {"thumbnail", "thumbnailUrl"};
        char *clean = json_strip(json, len, strip, 2);
        if (clean) {
            cJSON *root = cJSON_Parse(clean);
            if (root) {
                apply_media(jobj(root, "data"));
                cJSON_Delete(root);
            }
            free(clean);
        }
        return;
    }
    if (tlen == 8 && memcmp(t, "overview", 8) == 0) {
        static const char *const strip[] = {"notifications", "quickqa"};
        char *clean = json_strip(json, len, strip, 2);
        if (clean) {
            cJSON *root = cJSON_Parse(clean);
            if (root) {
                apply_overview(root);
                cJSON_Delete(root);
            }
            free(clean);
        }
        return;
    }
    if (tlen == 5 && memcmp(t, "token", 5) == 0) {
        cJSON *root = cJSON_ParseWithLength(json, len);
        if (root) {
            char token[CFG_TOKEN_MAX];
            jstr(root, "token", token, sizeof(token));
            if (token[0]) {
                config_set_token(token);
                ESP_LOGI(TAG, "access token rotated");
            }
            cJSON_Delete(root);
        }
        return;
    }
    if (tlen == 5 && memcmp(t, "error", 5) == 0) {
        char msg[64] = "host error";
        json_extract_string(json, "error", msg, sizeof(msg));
        app_state_set_link(true, msg);
        ESP_LOGW(TAG, "host error: %s", msg);
        return;
    }
    if (tlen == 7 && memcmp(t, "welcome", 7) == 0) {
        cJSON *root = cJSON_ParseWithLength(json, len);
        if (root) {
            apply_settings(jobj(root, "settings"));
            cJSON_Delete(root);
        }
        ESP_LOGI(TAG, "welcome frame");
        return;
    }
    if (tlen == 8 && memcmp(t, "settings", 8) == 0) {
        cJSON *root = cJSON_ParseWithLength(json, len);
        if (root) {
            apply_settings(jobj(root, "data"));
            cJSON_Delete(root);
        }
        return;
    }
    /* notifications, clients, settings, quickqa-*: deliberately ignored. */
}

/* ---------------- receive path ---------------- */

/**
 * Parsing runs here, not in the WebSocket event handler.
 *
 * esp_websocket_client posts its events to the default event loop, whose task
 * (sys_evt) has a 4 KB stack on this board. cJSON walking a full snapshot --
 * and the key stripping ahead of it -- overflows that stack, and the board
 * rebooted on the first frame from the host. A task of our own, with room to
 * work, takes the frame instead; the handler only reassembles and hands over.
 */
static void parser_task(void *arg)
{
    (void)arg;
    uint32_t len = 0;
    for (;;) {
        if (xQueueReceive(s_frames, &len, portMAX_DELAY) != pdTRUE) continue;
        if (len == 0) continue;
        dispatch_frame(s_frame, len);
    }
}

static void on_data(const esp_websocket_event_data_t *data)
{
    if (!data->data_ptr || data->data_len <= 0) return;
    const size_t total = (size_t)data->payload_len;
    if (total == 0 || total > RX_CAPACITY) return;
    if (data->payload_offset == 0) {
        s_rx_len = 0;
        s_rx_expect = total;
    }
    if (s_rx_expect != total || s_rx_len + (size_t)data->data_len > RX_CAPACITY) {
        s_rx_len = 0;
        s_rx_expect = total;
    }
    memcpy(s_rx + s_rx_len, data->data_ptr, (size_t)data->data_len);
    s_rx_len += (size_t)data->data_len;
    if (s_rx_len >= s_rx_expect) {
        s_rx[s_rx_expect] = '\0';
        if (s_frame && s_frames) {
            const uint32_t len = (uint32_t)s_rx_expect;
            memcpy(s_frame, s_rx, (size_t)len + 1);
            if (xQueueSend(s_frames, &len, 0) != pdTRUE) {
                /* the parser is still on the previous frame: the host sends a
                 * full snapshot again shortly, so dropping this one is safe */
                ESP_LOGD(TAG, "frame dropped, parser busy");
            }
        } else {
            dispatch_frame(s_rx, s_rx_expect);
        }
        s_rx_len = 0;
        s_rx_expect = 0;
    }
}

static void ws_event_handler(void *arg, esp_event_base_t base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)base;
    esp_websocket_event_data_t *data = (esp_websocket_event_data_t *)event_data;
    switch (event_id) {
    case WEBSOCKET_EVENT_CONNECTED: {
        ESP_LOGI(TAG, "connected to %s", s_uri);
        app_state_set_link(true, "已连接");
        app_state_lock();
        app_state_mut()->wifi_connected = true;
        app_state_unlock();
        app_state_mark_dirty(ST_DIRTY_LINK);
        break;
    }
    case WEBSOCKET_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "disconnected");
        app_state_set_link(false, "连接断开");
        break;
    case WEBSOCKET_EVENT_DATA:
        if (data->op_code == 0x01) on_data(data);
        break;
    case WEBSOCKET_EVENT_ERROR:
        ESP_LOGW(TAG, "transport error");
        app_state_set_link(false, "连接失败");
        break;
    case WEBSOCKET_EVENT_CLOSED:
        app_state_set_link(false, "连接关闭");
        break;
    default:
        break;
    }
}

static void uri_encode(const char *src, char *dst, size_t size)
{
    static const char *hex = "0123456789ABCDEF";
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)src; *p && o + 4 < size; p++) {
        const unsigned char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            dst[o++] = (char)c;
        } else {
            dst[o++] = '%';
            dst[o++] = hex[c >> 4];
            dst[o++] = hex[c & 0x0F];
        }
    }
    dst[o] = '\0';
}

esp_err_t dsh_client_start(void)
{
    if (s_running) return ESP_OK;
    const app_config_t *cfg = config_get();
    if (cfg->host[0] == '\0') {
        app_state_set_link(false, "未配置主机");
        return ESP_ERR_INVALID_STATE;
    }
    char token[CFG_TOKEN_MAX * 3];
    uri_encode(cfg->token, token, sizeof(token));
    if (token[0]) {
        snprintf(s_uri, sizeof(s_uri), "ws%s://%s:%u/ws?token=%s", cfg->tls ? "s" : "", cfg->host, cfg->port, token);
    } else {
        snprintf(s_uri, sizeof(s_uri), "ws%s://%s:%u/ws", cfg->tls ? "s" : "", cfg->host, cfg->port);
    }
    s_uri[sizeof(s_uri) - 1] = '\0';

    if (!s_rx) {
        s_rx = malloc(RX_CAPACITY + 1);
        if (!s_rx) {
            ESP_LOGE(TAG, "no rx buffer");
            return ESP_ERR_NO_MEM;
        }
    }
    if (!s_frame) {
        s_frame = malloc(RX_CAPACITY + 1);
        if (!s_frame) {
            ESP_LOGE(TAG, "no frame buffer");
            return ESP_ERR_NO_MEM;
        }
    }
    if (!s_frames) s_frames = xQueueCreate(1, sizeof(uint32_t));
    if (!s_parser_started) {
        s_parser_started = xTaskCreate(parser_task, "dsh-parse", 8192, NULL, 4, NULL) == pdPASS;
        if (!s_parser_started) ESP_LOGW(TAG, "parser task failed; parsing in the event task");
    }

    /* The host is usually named by LAN address and signs with its own CA, so
     * the chain is only checked when the user asks for it (the settings page's
     * "校验 TLS 证书" switch). The common-name check stays off either way: an
     * address literal is never a name in the certificate. */
    const bool verify = cfg->tls && cfg->tls_verify;
    esp_websocket_client_config_t wscfg = {
        .uri = s_uri,
        .buffer_size = 256 * 1024,
        .task_stack = 8192,
        .task_prio = 5,
        .network_timeout_ms = 10000,
        .reconnect_timeout_ms = 4000,
        .crt_bundle_attach = verify ? esp_crt_bundle_attach : NULL,
        .skip_cert_common_name_check = true,
        /* The handshake's User-Agent comes from this field, not from an extra
         * header: the transport always writes its own default ("ESP32 Websocket
         * Client") first, and the console reads the first one it sees. */
        .user_agent = "RC-Companion SmartThings (ESP32-S3)",
        .headers = "Accept: application/json\r\n",
    };
    s_client = esp_websocket_client_init(&wscfg);
    if (!s_client) {
        ESP_LOGE(TAG, "client init failed");
        return ESP_FAIL;
    }
    esp_websocket_register_events(s_client, WEBSOCKET_EVENT_ANY, ws_event_handler, NULL);
    esp_err_t err = esp_websocket_client_start(s_client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "start failed: %s", esp_err_to_name(err));
        esp_websocket_client_destroy(s_client);
        s_client = NULL;
        return err;
    }
    s_running = true;
    app_state_lock();
    utf8_copy(app_state_mut()->host, sizeof(app_state_mut()->host), cfg->host);
    app_state_mut()->port = cfg->port;
    app_state_mut()->tls = cfg->tls;
    app_state_unlock();
    app_state_mark_dirty(ST_DIRTY_LINK);
    ESP_LOGI(TAG, "connecting %s", s_uri);
    return ESP_OK;
}

void dsh_client_stop(void)
{
    if (!s_client) return;
    esp_websocket_client_stop(s_client);
    esp_websocket_client_destroy(s_client);
    s_client = NULL;
    s_running = false;
    app_state_set_link(false, "已停止");
}

void dsh_client_restart(void)
{
    dsh_client_stop();
    dsh_client_start();
}

bool dsh_client_is_connected(void)
{
    return s_client && esp_websocket_client_is_connected(s_client);
}

bool dsh_client_started(void)
{
    return s_running;
}

static esp_err_t send_json(const char *json)
{
    if (!s_client || !esp_websocket_client_is_connected(s_client)) return ESP_ERR_INVALID_STATE;
    const int len = (int)strlen(json);
    return esp_websocket_client_send_text(s_client, json, len, pdMS_TO_TICKS(2000));
}

esp_err_t dsh_client_send_action(const char *action)
{
    if (!action) return ESP_ERR_INVALID_ARG;
    char buf[128];
    snprintf(buf, sizeof(buf), "{\"type\":\"action\",\"action\":\"%s\"}", action);
    const esp_err_t err = send_json(buf);
    if (err != ESP_OK) ESP_LOGW(TAG, "action %s failed: %s", action, esp_err_to_name(err));
    return err;
}

esp_err_t dsh_client_refresh(void)
{
    return send_json("{\"type\":\"refresh\"}");
}
