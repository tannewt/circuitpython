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

#include "driver/i3c_master.h"
#include "driver/i3c_master_i2c.h"

typedef struct {
    mp_obj_base_t base;
    circuitpy_async_lock_obj_t lock;
    const mcu_pin_obj_t *scl;
    const mcu_pin_obj_t *sda;
    i3c_master_bus_handle_t handle;        // NULL once deinited
    uint32_t frequency;
    uint32_t i2c_frequency;
    uint32_t timeout_ms;
    i3c_master_i3c_device_table_handle_t targets;
    i3c_master_i3c_device_handle_t i3c_target;
    i3c_master_i2c_device_handle_t i2c_target;
    circuitpy_async_flag_t *done;
    mp_negative_errno_t result;
    bool present;
    bool async_active;
    uint8_t *tx_bounce;
    uint8_t *rx_bounce;
    uint8_t *read_destination;
    size_t read_length;
    size_t received_length;
} async_i3c_i3c_obj_t;
