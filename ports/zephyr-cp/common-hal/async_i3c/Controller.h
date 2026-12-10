// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#pragma once

#include "py/obj.h"
#include "py/mperrno.h"
#include "common-hal/microcontroller/Pin.h"
#include "supervisor/shared/async_flag.h"
#include "supervisor/shared/awaitable.h"

#include <zephyr/device.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/i3c.h>

typedef struct {
    mp_obj_base_t base;
    circuitpy_async_lock_obj_t lock;
    const struct device *i3c_device;       // NULL once a dynamic controller is deinited
    bool dynamic;
    const mcu_pin_obj_t *scl;
    const mcu_pin_obj_t *sda;
    uint32_t frequency;
    uint32_t i2c_frequency;
    circuitpy_async_flag_t *done;
    mp_negative_errno_t result;
    bool present;
    struct i3c_msg messages[2];
    struct i2c_msg i2c_messages[2];
    struct i3c_ccc_payload ccc;
    struct i3c_ccc_target_payload ccc_target;
} async_i3c_i3c_obj_t;

void common_hal_async_i3c_i3c_construct_from_device(async_i3c_i3c_obj_t *self,
    const struct device *i3c_device);
