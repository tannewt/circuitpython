// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#include "py/runtime.h"

#include "shared/runtime/buffer_helper.h"
#include "shared/runtime/context_manager_helpers.h"
#include "shared-bindings/i3cio/Controller.h"
#include "shared-bindings/microcontroller/Pin.h"
#include "shared-bindings/util.h"

//| class Controller:
//|     """Legacy I2C targets on an I3C controller, with the `busio.I2C` API.
//|
//|     The implementation uses `async_i3c.Controller` internally and waits for each operation. This
//|     allows existing I2C device drivers to use an I3C controller without changing their bus
//|     calls. Use `async_i3c.Controller` for native I3C targets, ENTDAA and CCC commands."""
//|
//|     def __init__(
//|         self,
//|         scl: microcontroller.Pin,
//|         sda: microcontroller.Pin,
//|         *,
//|         frequency: int = 100000,
//|         timeout: int = 255,
//|     ) -> None:
//|         """Construct an I2C-compatible interface on an I3C controller.
//|
//|         On Zephyr, the pins must match the pinctrl state of an enabled I3C controller.
//|
//|         :param ~microcontroller.Pin scl: The clock pin.
//|         :param ~microcontroller.Pin sda: The data pin.
//|         :param int frequency: The I2C clock frequency in Hertz.
//|         :param int timeout: The maximum transfer time in milliseconds. Ignored when the
//|             platform driver does not provide per-transfer timeouts."""
//|         ...
//|
static mp_obj_t i3cio_i3c_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw,
    const mp_obj_t *all_args) {
    enum { ARG_scl, ARG_sda, ARG_frequency, ARG_timeout };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_scl, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_sda, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_frequency, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 100000} },
        { MP_QSTR_timeout, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 255} },
    };
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, all_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    const mcu_pin_obj_t *scl = validate_obj_is_pin(args[ARG_scl].u_obj, MP_QSTR_scl);
    const mcu_pin_obj_t *sda = validate_obj_is_pin(args[ARG_sda].u_obj, MP_QSTR_sda);
    mp_arg_validate_int_min(args[ARG_frequency].u_int, 1, MP_QSTR_frequency);
    mp_arg_validate_int_min(args[ARG_timeout].u_int, 0, MP_QSTR_timeout);

    i3cio_i3c_obj_t *self = mp_obj_malloc_with_finaliser(i3cio_i3c_obj_t, &i3cio_i3c_type);
    common_hal_i3cio_i3c_construct(self, scl, sda, args[ARG_frequency].u_int, args[ARG_timeout].u_int);
    return MP_OBJ_FROM_PTR(self);
}

static void check_for_deinit(i3cio_i3c_obj_t *self) {
    if (common_hal_i3cio_i3c_deinited(self)) {
        raise_deinited_error();
    }
}

static void check_lock(i3cio_i3c_obj_t *self) {
    if (!common_hal_i3cio_i3c_has_lock(self)) {
        mp_raise_RuntimeError(MP_ERROR_TEXT("Function requires lock"));
    }
}

//|     def deinit(self) -> None:
//|         """Release control of the underlying hardware."""
//|         ...
//|
static mp_obj_t i3cio_i3c_obj_deinit(mp_obj_t self_in) {
    i3cio_i3c_obj_t *self = MP_OBJ_TO_PTR(self_in);
    common_hal_i3cio_i3c_deinit(self);
    return mp_const_none;
}
MP_DEFINE_CONST_FUN_OBJ_1(i3cio_i3c_deinit_obj, i3cio_i3c_obj_deinit);

//|     def __enter__(self) -> Controller:
//|         """No-op used by context managers."""
//|         ...
//|
//  Provided by context manager helper.

//|     def __exit__(self) -> None:
//|         """Automatically deinitializes the hardware when exiting a context."""
//|         ...
//|
//  Provided by context manager helper.

//|     def try_lock(self) -> bool:
//|         """Attempt to take the bus lock. Return ``True`` on success."""
//|         ...
//|
static mp_obj_t i3cio_i3c_obj_try_lock(mp_obj_t self_in) {
    i3cio_i3c_obj_t *self = MP_OBJ_TO_PTR(self_in);
    check_for_deinit(self);
    return mp_obj_new_bool(common_hal_i3cio_i3c_try_lock(self));
}
MP_DEFINE_CONST_FUN_OBJ_1(i3cio_i3c_try_lock_obj, i3cio_i3c_obj_try_lock);

//|     def unlock(self) -> None:
//|         """Release the bus lock."""
//|         ...
//|
static mp_obj_t i3cio_i3c_obj_unlock(mp_obj_t self_in) {
    i3cio_i3c_obj_t *self = MP_OBJ_TO_PTR(self_in);
    check_for_deinit(self);
    common_hal_i3cio_i3c_unlock(self);
    return mp_const_none;
}
MP_DEFINE_CONST_FUN_OBJ_1(i3cio_i3c_unlock_obj, i3cio_i3c_obj_unlock);

//|     def probe(self, address: int) -> bool:
//|         """Return whether a legacy I2C target acknowledges ``address``.
//|
//|         .. note:: Espressif's I3C driver does not support zero-length legacy I2C writes.
//|             On those boards this method returns ``False`` when the driver rejects the probe.
//|
//|         :param int address: 7-bit device address."""
//|         ...
//|
static mp_obj_t i3cio_i3c_probe(mp_obj_t self_in, mp_obj_t address_obj) {
    i3cio_i3c_obj_t *self = MP_OBJ_TO_PTR(self_in);
    check_for_deinit(self);
    check_lock(self);
    uint8_t address = mp_arg_validate_int_range(mp_obj_get_int(address_obj), 0, 0x7f, MP_QSTR_address);
    return mp_obj_new_bool(common_hal_i3cio_i3c_probe(self, address));
}
MP_DEFINE_CONST_FUN_OBJ_2(i3cio_i3c_probe_obj, i3cio_i3c_probe);

//|     def scan(self) -> List[int]:
//|         """Probe addresses from 0x08 through 0x77 and return those that respond."""
//|         ...
//|
static mp_obj_t i3cio_i3c_scan(mp_obj_t self_in) {
    i3cio_i3c_obj_t *self = MP_OBJ_TO_PTR(self_in);
    check_for_deinit(self);
    check_lock(self);
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (int address = 0x08; address < 0x78; address++) {
        if (common_hal_i3cio_i3c_probe(self, address)) {
            mp_obj_list_append(list, MP_OBJ_NEW_SMALL_INT(address));
        }
    }
    return list;
}
MP_DEFINE_CONST_FUN_OBJ_1(i3cio_i3c_scan_obj, i3cio_i3c_scan);

//|     import sys
//|
//|     def readfrom_into(
//|         self, address: int, buffer: WriteableBuffer, *, start: int = 0, end: int = sys.maxsize
//|     ) -> None:
//|         """Read into ``buffer[start:end]`` from a legacy I2C target. At least one byte must
//|         be read."""
//|         ...
//|
static mp_obj_t i3cio_i3c_readfrom_into(size_t n_args, const mp_obj_t *pos_args, mp_map_t *kw_args) {
    enum { ARG_address, ARG_buffer, ARG_start, ARG_end };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_address, MP_ARG_REQUIRED | MP_ARG_INT },
        { MP_QSTR_buffer, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_start, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 0} },
        { MP_QSTR_end, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = INT_MAX} },
    };
    i3cio_i3c_obj_t *self = MP_OBJ_TO_PTR(pos_args[0]);
    check_for_deinit(self);
    check_lock(self);
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args - 1, pos_args + 1, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    uint8_t address = mp_arg_validate_int_range(args[ARG_address].u_int, 0, 0x7f, MP_QSTR_address);
    size_t len;
    uint8_t *data = buffer_slice(args[ARG_buffer].u_obj, args[ARG_start].u_int,
        args[ARG_end].u_int, MP_BUFFER_WRITE, &len);
    mp_arg_validate_length_min(len, 1, MP_QSTR_buffer);
    mp_negative_errno_t status = common_hal_i3cio_i3c_read(self, address, data, len);
    if (status != 0) {
        mp_raise_OSError(-status);
    }
    return mp_const_none;
}
MP_DEFINE_CONST_FUN_OBJ_KW(i3cio_i3c_readfrom_into_obj, 1, i3cio_i3c_readfrom_into);

//|     def writeto(
//|         self, address: int, buffer: ReadableBuffer, *, start: int = 0, end: int = sys.maxsize
//|     ) -> None:
//|         """Write ``buffer[start:end]`` to a legacy I2C target and then send STOP. A zero-length
//|         write is permitted as a probe where supported by the platform driver."""
//|         ...
//|
static mp_obj_t i3cio_i3c_writeto(size_t n_args, const mp_obj_t *pos_args, mp_map_t *kw_args) {
    enum { ARG_address, ARG_buffer, ARG_start, ARG_end };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_address, MP_ARG_REQUIRED | MP_ARG_INT },
        { MP_QSTR_buffer, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_start, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 0} },
        { MP_QSTR_end, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = INT_MAX} },
    };
    i3cio_i3c_obj_t *self = MP_OBJ_TO_PTR(pos_args[0]);
    check_for_deinit(self);
    check_lock(self);
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args - 1, pos_args + 1, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    uint8_t address = mp_arg_validate_int_range(args[ARG_address].u_int, 0, 0x7f, MP_QSTR_address);
    size_t len;
    uint8_t *data = buffer_slice(args[ARG_buffer].u_obj, args[ARG_start].u_int,
        args[ARG_end].u_int, MP_BUFFER_READ, &len);
    mp_negative_errno_t status = common_hal_i3cio_i3c_write(self, address, data, len);
    if (status != 0) {
        mp_raise_OSError(-status);
    }
    return mp_const_none;
}
MP_DEFINE_CONST_FUN_OBJ_KW(i3cio_i3c_writeto_obj, 1, i3cio_i3c_writeto);

//|     def writeto_then_readfrom(
//|         self,
//|         address: int,
//|         out_buffer: ReadableBuffer,
//|         in_buffer: WriteableBuffer,
//|         *,
//|         out_start: int = 0,
//|         out_end: int = sys.maxsize,
//|         in_start: int = 0,
//|         in_end: int = sys.maxsize,
//|     ) -> None:
//|         """Write to a legacy I2C target, send a repeated START, and read into ``in_buffer``.
//|         The output and input buffers may be the same object."""
//|         ...
//|
//|
static mp_obj_t i3cio_i3c_writeto_then_readfrom(size_t n_args, const mp_obj_t *pos_args,
    mp_map_t *kw_args) {
    enum { ARG_address, ARG_out_buffer, ARG_in_buffer, ARG_out_start, ARG_out_end, ARG_in_start, ARG_in_end };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_address, MP_ARG_REQUIRED | MP_ARG_INT },
        { MP_QSTR_out_buffer, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_in_buffer, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_out_start, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 0} },
        { MP_QSTR_out_end, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = INT_MAX} },
        { MP_QSTR_in_start, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 0} },
        { MP_QSTR_in_end, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = INT_MAX} },
    };
    i3cio_i3c_obj_t *self = MP_OBJ_TO_PTR(pos_args[0]);
    check_for_deinit(self);
    check_lock(self);
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args - 1, pos_args + 1, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    uint8_t address = mp_arg_validate_int_range(args[ARG_address].u_int, 0, 0x7f, MP_QSTR_address);
    size_t out_len, in_len;
    const uint8_t *out_data = buffer_slice(args[ARG_out_buffer].u_obj, args[ARG_out_start].u_int,
        args[ARG_out_end].u_int, MP_BUFFER_READ, &out_len);
    uint8_t *in_data = buffer_slice(args[ARG_in_buffer].u_obj, args[ARG_in_start].u_int,
        args[ARG_in_end].u_int, MP_BUFFER_WRITE, &in_len);
    mp_arg_validate_length_min(in_len, 1, MP_QSTR_in_buffer);
    mp_negative_errno_t status = common_hal_i3cio_i3c_write_read(self, address, out_data, out_len,
        in_data, in_len);
    if (status != 0) {
        mp_raise_OSError(-status);
    }
    return mp_const_none;
}
MP_DEFINE_CONST_FUN_OBJ_KW(i3cio_i3c_writeto_then_readfrom_obj, 1, i3cio_i3c_writeto_then_readfrom);

static const mp_rom_map_elem_t i3cio_i3c_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR_deinit), MP_ROM_PTR(&i3cio_i3c_deinit_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&i3cio_i3c_deinit_obj) },
    { MP_ROM_QSTR(MP_QSTR___enter__), MP_ROM_PTR(&default___enter___obj) },
    { MP_ROM_QSTR(MP_QSTR___exit__), MP_ROM_PTR(&default___exit___obj) },
    { MP_ROM_QSTR(MP_QSTR_probe), MP_ROM_PTR(&i3cio_i3c_probe_obj) },
    { MP_ROM_QSTR(MP_QSTR_scan), MP_ROM_PTR(&i3cio_i3c_scan_obj) },
    { MP_ROM_QSTR(MP_QSTR_try_lock), MP_ROM_PTR(&i3cio_i3c_try_lock_obj) },
    { MP_ROM_QSTR(MP_QSTR_unlock), MP_ROM_PTR(&i3cio_i3c_unlock_obj) },
    { MP_ROM_QSTR(MP_QSTR_readfrom_into), MP_ROM_PTR(&i3cio_i3c_readfrom_into_obj) },
    { MP_ROM_QSTR(MP_QSTR_writeto), MP_ROM_PTR(&i3cio_i3c_writeto_obj) },
    { MP_ROM_QSTR(MP_QSTR_writeto_then_readfrom), MP_ROM_PTR(&i3cio_i3c_writeto_then_readfrom_obj) },
};
static MP_DEFINE_CONST_DICT(i3cio_i3c_locals_dict, i3cio_i3c_locals_dict_table);

MP_DEFINE_CONST_OBJ_TYPE(
    i3cio_i3c_type,
    MP_QSTR_Controller,
    MP_TYPE_FLAG_NONE,
    make_new, i3cio_i3c_make_new,
    locals_dict, &i3cio_i3c_locals_dict
    );
