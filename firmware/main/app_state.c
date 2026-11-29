#include "app_state.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "util.h"

static app_state_t s_state;
static SemaphoreHandle_t s_lock;
static uint32_t s_dirty = ST_DIRTY_ALL;

void app_state_init(void)
{
    memset(&s_state, 0, sizeof(s_state));
    s_lock = xSemaphoreCreateMutex();
    const app_config_t *cfg = config_get();
    utf8_copy(s_state.host, sizeof(s_state.host), cfg->host);
    s_state.port = cfg->port;
    s_state.tls = cfg->tls;
    s_state.rotation = cfg->rotation;
    s_state.auto_rotate = cfg->auto_rotate;
    s_state.brightness = cfg->brightness;
    s_state.batt_percent = -1;
    s_dirty = ST_DIRTY_ALL;
}

void app_state_lock(void)
{
    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
}

void app_state_unlock(void)
{
    if (s_lock) xSemaphoreGive(s_lock);
}

app_state_t *app_state_mut(void)
{
    return &s_state;
}

void app_state_snapshot(app_state_t *out)
{
    if (!out) return;
    app_state_lock();
    *out = s_state;
    app_state_unlock();
}

void app_state_mark_dirty(uint32_t flags)
{
    app_state_lock();
    s_dirty |= flags;
    app_state_unlock();
}

uint32_t app_state_take_dirty(void)
{
    app_state_lock();
    const uint32_t value = s_dirty;
    s_dirty = 0;
    app_state_unlock();
    return value;
}

void app_state_set_link(bool connected, const char *note)
{
    app_state_lock();
    if (s_state.ws_connected != connected) {
        s_state.connected_since_ms = connected ? now_ms() : 0;
    }
    s_state.ws_connected = connected;
    if (note) utf8_copy(s_state.note, sizeof(s_state.note), note);
    s_dirty |= ST_DIRTY_LINK;
    app_state_unlock();
}
