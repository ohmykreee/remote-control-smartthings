/** Shared I2C master bus (touch controller + IMU). */
#pragma once

#include "esp_err.h"
#include "driver/i2c_master.h"

esp_err_t i2c_bus_init(void);
i2c_master_bus_handle_t i2c_bus_handle(void);

/** Serialise multi-step transactions from the touch and IMU tasks. */
void i2c_bus_lock(void);
void i2c_bus_unlock(void);
