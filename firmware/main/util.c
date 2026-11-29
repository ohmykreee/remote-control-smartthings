#include "util.h"

#include <stdio.h>
#include <string.h>

#include "esp_timer.h"

int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static size_t utf8_trim(const char *src, size_t len)
{
    /* Drop a trailing incomplete multi-byte sequence. */
    size_t i = len;
    while (i > 0 && i > len - 4) {
        const unsigned char c = (unsigned char)src[i - 1];
        if (c < 0x80) break;
        if ((c & 0xC0) != 0x80) {
            const size_t need = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : 2;
            if (len - (i - 1) < need) i -= 1;
            break;
        }
        i -= 1;
    }
    return i;
}

void utf8_copy(char *dst, size_t dst_size, const char *src)
{
    if (!dst || dst_size == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t len = strlen(src);
    if (len >= dst_size) {
        len = dst_size - 1;
        len = utf8_trim(src, len);
    }
    /* memmove, not memcpy: callers copy a field onto itself (the station-join
     * path hands config_get()->wifi_ssid back to the same field), and clearing
     * dst first -- or copying with overlapping ranges -- would empty it. */
    memmove(dst, src, len);
    dst[len] = '\0';
}

void utf8_append(char *dst, size_t dst_size, const char *src)
{
    if (!dst || dst_size == 0 || !src) return;
    const size_t used = strlen(dst);
    if (used + 1 >= dst_size) return;
    utf8_copy(dst + used, dst_size - used, src);
}

bool json_extract_string(const char *json, const char *key, char *out, size_t out_size)
{
    if (!json || !key || !out || out_size == 0) return false;
    char pattern[64];
    const int n = snprintf(pattern, sizeof(pattern), "\"%s\":\"", key);
    if (n <= 0 || (size_t)n >= sizeof(pattern)) return false;
    const char *p = strstr(json, pattern);
    if (!p) return false;
    p += n;
    const char *end = strchr(p, '"');
    if (!end) return false;
    size_t len = (size_t)(end - p);
    if (len >= out_size) {
        len = out_size - 1;
        len = utf8_trim(p, len);
    }
    memcpy(out, p, len);
    out[len] = '\0';
    return true;
}
