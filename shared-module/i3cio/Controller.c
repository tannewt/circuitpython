// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#include "shared-module/i3cio/Controller.h"

#include "py/mphal.h"
#include "py/runtime.h"
#include "shared/runtime/interrupt_char.h"

static bool wait(circuitpy_async_flag_t *done) {
    while (!CIRCUITPY_ASYNC_FLAG_IS_SET(done)) {
        RUN_BACKGROUND_TASKS;
        if (mp_hal_is_interrupted()) {
            return false;
        }
    }
    return true;
}

static mp_negative_errno_t finish(i3cio_i3c_obj_t *self) {
    if (!wait(&self->done)) {
        common_hal_async_i3c_i3c_cancel(&self->async_i3c, &self->done);
        mp_handle_pending(true);
        return -MP_EINTR;
    }
    return common_hal_async_i3c_i3c_finish(&self->async_i3c, &self->done);
}

void common_hal_i3cio_i3c_construct(i3cio_i3c_obj_t *self, const mcu_pin_obj_t *scl,
    const mcu_pin_obj_t *sda, uint32_t frequency, uint32_t timeout_ms) {
    common_hal_async_i3c_i3c_construct(&self->async_i3c, scl, sda,
        ASYNC_I3C_DEFAULT_FREQUENCY, frequency, timeout_ms);
}

bool common_hal_i3cio_i3c_deinited(i3cio_i3c_obj_t *self) {
    return common_hal_async_i3c_i3c_deinited(&self->async_i3c);
}

void common_hal_i3cio_i3c_deinit(i3cio_i3c_obj_t *self) {
    common_hal_async_i3c_i3c_deinit(&self->async_i3c);
}

void common_hal_i3cio_i3c_mark_deinit(i3cio_i3c_obj_t *self) {
    common_hal_async_i3c_i3c_mark_deinit(&self->async_i3c);
}

bool common_hal_i3cio_i3c_try_lock(i3cio_i3c_obj_t *self) {
    if (common_hal_i3cio_i3c_deinited(self)) {
        return false;
    }
    return circuitpy_async_lock_try(common_hal_async_i3c_i3c_get_lock(&self->async_i3c));
}

bool common_hal_i3cio_i3c_has_lock(i3cio_i3c_obj_t *self) {
    return circuitpy_async_lock_held(common_hal_async_i3c_i3c_get_lock(&self->async_i3c));
}

void common_hal_i3cio_i3c_unlock(i3cio_i3c_obj_t *self) {
    circuitpy_async_lock_release(common_hal_async_i3c_i3c_get_lock(&self->async_i3c));
}

bool common_hal_i3cio_i3c_probe(i3cio_i3c_obj_t *self, uint8_t address) {
    common_hal_async_i3c_i3c_probe_start(&self->async_i3c, address, &self->done);
    if (finish(self) != 0) {
        return false;
    }
    return common_hal_async_i3c_i3c_probe_present(&self->async_i3c);
}

mp_negative_errno_t common_hal_i3cio_i3c_write(i3cio_i3c_obj_t *self, uint8_t address,
    const uint8_t *data, size_t len) {
    common_hal_async_i3c_i3c_write_start(&self->async_i3c, address, data, len, true, &self->done);
    return finish(self);
}

mp_negative_errno_t common_hal_i3cio_i3c_read(i3cio_i3c_obj_t *self, uint8_t address,
    uint8_t *data, size_t len) {
    common_hal_async_i3c_i3c_read_start(&self->async_i3c, address, data, len, true, &self->done);
    return finish(self);
}

mp_negative_errno_t common_hal_i3cio_i3c_write_read(i3cio_i3c_obj_t *self, uint8_t address,
    const uint8_t *out_data, size_t out_len, uint8_t *in_data, size_t in_len) {
    common_hal_async_i3c_i3c_write_read_start(&self->async_i3c, address, out_data, out_len,
        in_data, in_len, true, &self->done);
    return finish(self);
}
