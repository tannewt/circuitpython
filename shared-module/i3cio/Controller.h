// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#pragma once

#include "shared-bindings/async_i3c/Controller.h"

extern const mp_obj_type_t i3cio_i3c_type;

typedef struct {
    mp_obj_base_t base;
    async_i3c_i3c_obj_t async_i3c;
    circuitpy_async_flag_t done;
} i3cio_i3c_obj_t;

void common_hal_i3cio_i3c_construct(i3cio_i3c_obj_t *self, const mcu_pin_obj_t *scl,
    const mcu_pin_obj_t *sda, uint32_t frequency, uint32_t timeout_ms);
bool common_hal_i3cio_i3c_deinited(i3cio_i3c_obj_t *self);
void common_hal_i3cio_i3c_deinit(i3cio_i3c_obj_t *self);
void common_hal_i3cio_i3c_mark_deinit(i3cio_i3c_obj_t *self);
bool common_hal_i3cio_i3c_try_lock(i3cio_i3c_obj_t *self);
bool common_hal_i3cio_i3c_has_lock(i3cio_i3c_obj_t *self);
void common_hal_i3cio_i3c_unlock(i3cio_i3c_obj_t *self);
bool common_hal_i3cio_i3c_probe(i3cio_i3c_obj_t *self, uint8_t address);
mp_negative_errno_t common_hal_i3cio_i3c_write(i3cio_i3c_obj_t *self, uint8_t address,
    const uint8_t *data, size_t len);
mp_negative_errno_t common_hal_i3cio_i3c_read(i3cio_i3c_obj_t *self, uint8_t address,
    uint8_t *data, size_t len);
mp_negative_errno_t common_hal_i3cio_i3c_write_read(i3cio_i3c_obj_t *self, uint8_t address,
    const uint8_t *out_data, size_t out_len, uint8_t *in_data, size_t in_len);
