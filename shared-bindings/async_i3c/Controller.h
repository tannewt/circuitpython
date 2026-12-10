// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#pragma once

#include "py/obj.h"
#include "py/mperrno.h"
#include "common-hal/async_i3c/Controller.h"
#include "common-hal/microcontroller/Pin.h"
#include "supervisor/shared/async_flag.h"

#define ASYNC_I3C_DEFAULT_FREQUENCY 12500000
#define ASYNC_I3C_DEFAULT_I2C_FREQUENCY 400000

extern const mp_obj_type_t async_i3c_i3c_type;

typedef struct {
    uint8_t dynamic_address;
    uint8_t static_address;
    uint8_t bcr;
    uint8_t dcr;
    uint64_t pid;
} async_i3c_target_info_t;

void common_hal_async_i3c_i3c_construct(async_i3c_i3c_obj_t *self,
    const mcu_pin_obj_t *scl, const mcu_pin_obj_t *sda,
    uint32_t frequency, uint32_t i2c_frequency, uint32_t timeout_ms);
bool common_hal_async_i3c_i3c_deinited(async_i3c_i3c_obj_t *self);
void common_hal_async_i3c_i3c_deinit(async_i3c_i3c_obj_t *self);
void common_hal_async_i3c_i3c_mark_deinit(async_i3c_i3c_obj_t *self);
uint32_t common_hal_async_i3c_i3c_get_frequency(async_i3c_i3c_obj_t *self);
uint32_t common_hal_async_i3c_i3c_get_i2c_frequency(async_i3c_i3c_obj_t *self);
circuitpy_async_lock_obj_t *common_hal_async_i3c_i3c_get_lock(async_i3c_i3c_obj_t *self);

// A start function sets done when the operation completes, possibly from an ISR. Buffers remain
// owned by the caller and must stay valid until then. The object holds all per-operation state.
void *common_hal_async_i3c_i3c_write_start(async_i3c_i3c_obj_t *self, uint8_t address,
    const uint8_t *data, size_t len, bool i2c, circuitpy_async_flag_t *done);
void *common_hal_async_i3c_i3c_read_start(async_i3c_i3c_obj_t *self, uint8_t address,
    uint8_t *data, size_t len, bool i2c, circuitpy_async_flag_t *done);
void *common_hal_async_i3c_i3c_write_read_start(async_i3c_i3c_obj_t *self, uint8_t address,
    const uint8_t *out_data, size_t out_len, uint8_t *in_data, size_t in_len, bool i2c,
    circuitpy_async_flag_t *done);
void *common_hal_async_i3c_i3c_probe_start(async_i3c_i3c_obj_t *self, uint8_t address,
    circuitpy_async_flag_t *done);
void *common_hal_async_i3c_i3c_ccc_write_start(async_i3c_i3c_obj_t *self, uint8_t command,
    uint8_t address, const uint8_t *data, size_t len, circuitpy_async_flag_t *done);
void *common_hal_async_i3c_i3c_ccc_read_start(async_i3c_i3c_obj_t *self, uint8_t command,
    uint8_t address, uint8_t *data, size_t len, circuitpy_async_flag_t *done);
void *common_hal_async_i3c_i3c_assign_dynamic_addresses_start(async_i3c_i3c_obj_t *self,
    circuitpy_async_flag_t *done);

// Finish the operation associated with done. Returns zero or a negative MP errno. Finishing also
// releases temporary driver objects and bounce buffers. A mismatched, already-finished operation
// is a no-op. Cancellation waits for drivers without cancellation support and never raises.
mp_negative_errno_t common_hal_async_i3c_i3c_finish(async_i3c_i3c_obj_t *self,
    circuitpy_async_flag_t *done);
void common_hal_async_i3c_i3c_cancel(async_i3c_i3c_obj_t *self, circuitpy_async_flag_t *done);
bool common_hal_async_i3c_i3c_probe_present(async_i3c_i3c_obj_t *self);

size_t common_hal_async_i3c_i3c_target_count(async_i3c_i3c_obj_t *self);
bool common_hal_async_i3c_i3c_target_info(async_i3c_i3c_obj_t *self, size_t index,
    async_i3c_target_info_t *info);
