#include "timekeeper.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#include "esp_log.h"
#include "esp_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "time";
static bool s_sntp_started;

static bool epoch_ok(time_t t)
{
    return t > 1700000000; /* 2023-11-14 */
}

void timekeeper_set_epoch(int64_t epoch)
{
    if (epoch <= 1700000000) return;
    struct timeval tv = {
        .tv_sec = (time_t)epoch,
        .tv_usec = 0,
    };
    settimeofday(&tv, NULL);
}

/* Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm). */
static int64_t days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

static int64_t epoch_from_utc(const struct tm *tm)
{
    const int64_t days = days_from_civil(tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday);
    return days * 86400 + tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec;
}

bool timekeeper_set_from_iso(const char *iso)
{
    if (!iso || strlen(iso) < 19) return false;
    struct tm tm = {0};
    int year = 0, mon = 0, day = 0, hour = 0, min = 0, sec = 0;
    if (sscanf(iso, "%d-%d-%dT%d:%d:%d", &year, &mon, &day, &hour, &min, &sec) < 5) return false;
    tm.tm_year = year - 1900;
    tm.tm_mon = mon - 1;
    tm.tm_mday = day;
    tm.tm_hour = hour;
    tm.tm_min = min;
    tm.tm_sec = sec;
    tm.tm_isdst = -1;

    int offset_min = 0;
    const char *p = strchr(iso, 'T');
    if (p) {
        p += 5; /* skip hh:mm */
        if (*p == '+' || *p == '-') {
            const int sign = (*p == '-') ? -1 : 1;
            int oh = 0, om = 0;
            if (sscanf(p + 1, "%2d:%2d", &oh, &om) >= 1) {
                offset_min = sign * (oh * 60 + om);
            }
        }
    }
    const int64_t epoch = epoch_from_utc(&tm) - (int64_t)offset_min * 60;
    timekeeper_set_epoch(epoch);
    ESP_LOGI(TAG, "clock set from '%s' (offset %d min)", iso, offset_min);
    return true;
}

static void sntp_sync_cb(struct timeval *tv)
{
    ESP_LOGI(TAG, "SNTP synced: %lld", (long long)tv->tv_sec);
}

void timekeeper_init(void)
{
    setenv("TZ", "CST-8", 1);
    tzset();
}

void timekeeper_sntp_start(void)
{
    if (s_sntp_started) return;
    s_sntp_started = true;
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "ntp.aliyun.com");
    esp_sntp_setservername(1, "cn.pool.ntp.org");
    esp_sntp_setservername(2, "pool.ntp.org");
    sntp_set_time_sync_notification_cb(sntp_sync_cb);
    esp_sntp_init();
    ESP_LOGI(TAG, "SNTP started");
}

bool timekeeper_valid(void)
{
    return epoch_ok(time(NULL));
}

bool timekeeper_local(struct tm *out)
{
    if (!out) return false;
    const time_t now = time(NULL);
    if (!epoch_ok(now)) return false;
    localtime_r(&now, out);
    return true;
}

void timekeeper_hm(char *out, size_t size)
{
    if (!out || size == 0) return;
    struct tm tm;
    if (!timekeeper_local(&tm)) {
        snprintf(out, size, "--:--");
        return;
    }
    snprintf(out, size, "%02d:%02d", tm.tm_hour, tm.tm_min);
}

void timekeeper_date(char *out, size_t size)
{
    if (!out || size == 0) return;
    struct tm tm;
    if (!timekeeper_local(&tm)) {
        snprintf(out, size, "等待校时");
        return;
    }
    static const char *kWeek[] = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};
    snprintf(out, size, "%d月%d日 %s", tm.tm_mon + 1, tm.tm_mday, kWeek[tm.tm_wday]);
}
