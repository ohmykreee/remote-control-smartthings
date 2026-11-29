#pragma once
#include <stdint.h>
int64_t sim_now_us(void);
static inline int64_t esp_timer_get_time(void) { return sim_now_us(); }
