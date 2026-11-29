/** Battery voltage through the on-board 200K/100K divider (GPIO1). */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

esp_err_t battery_init(void);

/** Read the pack voltage and estimate charge. Cached value if the ADC fails. */
void battery_read(float *volts, int *percent);

/** Last cached reading. */
float battery_volts(void);
int battery_percent(void);
