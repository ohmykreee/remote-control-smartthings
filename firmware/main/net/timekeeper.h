/** Wall clock: SNTP when the internet is reachable, plus weather timestamps. */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

void timekeeper_init(void);
void timekeeper_sntp_start(void);
bool timekeeper_valid(void);

/** Set the clock from a Unix timestamp (seconds). */
void timekeeper_set_epoch(int64_t epoch);

/** Parse ISO-8601 local time, e.g. "2026-11-28T23:15+08:00". */
bool timekeeper_set_from_iso(const char *iso);

/** Current local time; returns false until the clock has been set. */
bool timekeeper_local(struct tm *out);

/** "10:08" / "2026-11-29" helpers, empty string when unsynced. */
void timekeeper_hm(char *out, size_t size);
void timekeeper_date(char *out, size_t size);
