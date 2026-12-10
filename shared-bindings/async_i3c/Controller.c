// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#include <stdint.h>

#include "py/objproperty.h"
#include "py/runtime.h"
#include "supervisor/shared/awaitable.h"

#include "shared/runtime/buffer_helper.h"
#include "shared/runtime/context_manager_helpers.h"
#include "shared-bindings/async_i3c/Controller.h"
#include "shared-bindings/async_i3c/Target.h"
#include "shared-bindings/microcontroller/Pin.h"
#include "shared-bindings/util.h"

//| class Controller:
//|     """An I3C controller whose operations are awaited.
//|
//|     Private I3C transfers, Common Command Code (CCC) transfers and Enter Dynamic Address
//|     Assignment (ENTDAA) are supported. Hold `lock` around each operation or transaction.
//|     Operations without native asynchronous driver support may finish synchronously.
//|
//|     Use `i3cio.I3C` instead for legacy I2C targets on an I3C controller."""
//|
//|     def __init__(
//|         self,
//|         scl: microcontroller.Pin,
//|         sda: microcontroller.Pin,
//|         *,
//|         frequency: int = 12500000,
//|         i2c_frequency: int = 400000,
//|         timeout: int = 1000,
//|     ) -> None:
//|         """Construct an I3C controller on the given pins.
//|
//|         On Zephyr, the pins must match the pinctrl state of an enabled I3C controller.
//|
//|         :param ~microcontroller.Pin scl: The clock pin.
//|         :param ~microcontroller.Pin sda: The data pin.
//|         :param int frequency: The I3C push-pull SCL frequency in Hertz.
//|         :param int i2c_frequency: The SCL frequency for legacy I2C targets in Hertz.
//|         :param int timeout: The maximum transfer time in milliseconds. Ignored when the
//|             platform driver does not provide per-transfer timeouts."""
//|         ...
//|
static mp_obj_t async_i3c_i3c_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw,
    const mp_obj_t *all_args) {
    enum { ARG_scl, ARG_sda, ARG_frequency, ARG_i2c_frequency, ARG_timeout };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_scl, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_sda, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_frequency, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = ASYNC_I3C_DEFAULT_FREQUENCY} },
        { MP_QSTR_i2c_frequency, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = ASYNC_I3C_DEFAULT_I2C_FREQUENCY} },
        { MP_QSTR_timeout, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 1000} },
    };
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, all_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    const mcu_pin_obj_t *scl = validate_obj_is_pin(args[ARG_scl].u_obj, MP_QSTR_scl);
    const mcu_pin_obj_t *sda = validate_obj_is_pin(args[ARG_sda].u_obj, MP_QSTR_sda);
    mp_arg_validate_int_min(args[ARG_frequency].u_int, 1, MP_QSTR_frequency);
    mp_arg_validate_int_min(args[ARG_i2c_frequency].u_int, 1, MP_QSTR_i2c_frequency);
    mp_arg_validate_int_min(args[ARG_timeout].u_int, 0, MP_QSTR_timeout);

    async_i3c_i3c_obj_t *self = mp_obj_malloc_with_finaliser(async_i3c_i3c_obj_t, &async_i3c_i3c_type);
    common_hal_async_i3c_i3c_construct(self, scl, sda, args[ARG_frequency].u_int,
        args[ARG_i2c_frequency].u_int, args[ARG_timeout].u_int);
    return MP_OBJ_FROM_PTR(self);
}

static MP_NOINLINE async_i3c_i3c_obj_t *checked_i3c(mp_obj_t self_in) {
    async_i3c_i3c_obj_t *self = MP_OBJ_TO_PTR(mp_arg_validate_type(self_in, &async_i3c_i3c_type,
        MP_QSTR_self));
    if (common_hal_async_i3c_i3c_deinited(self)) {
        raise_deinited_error();
    }
    return self;
}

static MP_NOINLINE async_i3c_i3c_obj_t *locked_i3c(mp_obj_t self_in) {
    async_i3c_i3c_obj_t *self = checked_i3c(self_in);
    if (!circuitpy_async_lock_held(common_hal_async_i3c_i3c_get_lock(self))) {
        mp_raise_RuntimeError(MP_ERROR_TEXT("Function requires lock"));
    }
    return self;
}

//|     def deinit(self) -> None:
//|         """Release the controller. A transfer still running is allowed to finish first."""
//|         ...
//|
static mp_obj_t async_i3c_i3c_obj_deinit(mp_obj_t self_in) {
    async_i3c_i3c_obj_t *self = MP_OBJ_TO_PTR(self_in);
    common_hal_async_i3c_i3c_deinit(self);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(async_i3c_i3c_deinit_obj, async_i3c_i3c_obj_deinit);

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

static mp_obj_t async_i3c_i3c_operation_end(mp_obj_t self_in, void *context,
    circuitpy_async_flag_t *done) {
    async_i3c_i3c_obj_t *self = MP_OBJ_TO_PTR(self_in);
    mp_negative_errno_t status = common_hal_async_i3c_i3c_finish(self, done);
    if (status != 0) {
        mp_raise_OSError(-status);
    }
    return mp_const_none;
}

static void async_i3c_i3c_operation_cancel(mp_obj_t self_in, void *context,
    circuitpy_async_flag_t *done) {
    common_hal_async_i3c_i3c_cancel(MP_OBJ_TO_PTR(self_in), done);
}

static uint8_t validate_address(mp_obj_t address_obj) {
    return mp_arg_validate_int_range(mp_obj_get_int(address_obj), 0, 0x7f, MP_QSTR_address);
}

//|     import sys
//|
//|     async def writeto(
//|         self, address: int, buffer: ReadableBuffer, *, start: int = 0, end: int = sys.maxsize
//|     ) -> None:
//|         """Write to the I3C target's dynamic ``address`` and then send STOP.
//|
//|         Run `assign_dynamic_addresses` before addressing targets that have not yet been
//|         assigned a dynamic address. A zero-length write completes without bus traffic.
//|
//|         :param int address: 7-bit dynamic target address.
//|         :param ~circuitpython_typing.ReadableBuffer buffer: Bytes to write.
//|         :param int start: Beginning of the buffer slice.
//|         :param int end: End of the buffer slice; by default, use ``len(buffer)``."""
//|         ...
//|
static void *async_i3c_i3c_writeto(circuitpy_async_flag_t *done, size_t n_args,
    const mp_obj_t *pos_args, mp_map_t *kw_args) {
    enum { ARG_address, ARG_buffer, ARG_start, ARG_end };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_address, MP_ARG_REQUIRED | MP_ARG_INT },
        { MP_QSTR_buffer, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_start, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 0} },
        { MP_QSTR_end, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = INT_MAX} },
    };
    async_i3c_i3c_obj_t *self = locked_i3c(pos_args[0]);
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args - 1, pos_args + 1, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    size_t len;
    uint8_t *data = buffer_slice(args[ARG_buffer].u_obj, args[ARG_start].u_int,
        args[ARG_end].u_int, MP_BUFFER_READ, &len);
    return common_hal_async_i3c_i3c_write_start(self,
        mp_arg_validate_int_range(args[ARG_address].u_int, 0, 0x7f, MP_QSTR_address),
        data, len, false, done);
}
static CIRCUITPY_DEFINE_ASYNC_FUN_OBJ_KW(async_i3c_i3c_writeto_obj, 1, async_i3c_i3c_writeto,
    async_i3c_i3c_operation_end, async_i3c_i3c_operation_cancel);

//|     async def readfrom_into(
//|         self, address: int, buffer: WriteableBuffer, *, start: int = 0, end: int = sys.maxsize
//|     ) -> None:
//|         """Read from the I3C target's dynamic ``address`` into ``buffer[start:end]``.
//|         At least one byte must be read.
//|
//|         :param int address: 7-bit dynamic target address.
//|         :param ~circuitpython_typing.WriteableBuffer buffer: Buffer to read into.
//|         :param int start: Beginning of the buffer slice.
//|         :param int end: End of the buffer slice; by default, use ``len(buffer)``."""
//|         ...
//|
static void *async_i3c_i3c_readfrom_into(circuitpy_async_flag_t *done, size_t n_args,
    const mp_obj_t *pos_args, mp_map_t *kw_args) {
    enum { ARG_address, ARG_buffer, ARG_start, ARG_end };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_address, MP_ARG_REQUIRED | MP_ARG_INT },
        { MP_QSTR_buffer, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_start, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 0} },
        { MP_QSTR_end, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = INT_MAX} },
    };
    async_i3c_i3c_obj_t *self = locked_i3c(pos_args[0]);
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args - 1, pos_args + 1, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    size_t len;
    uint8_t *data = buffer_slice(args[ARG_buffer].u_obj, args[ARG_start].u_int,
        args[ARG_end].u_int, MP_BUFFER_WRITE, &len);
    mp_arg_validate_length_min(len, 1, MP_QSTR_buffer);
    return common_hal_async_i3c_i3c_read_start(self,
        mp_arg_validate_int_range(args[ARG_address].u_int, 0, 0x7f, MP_QSTR_address),
        data, len, false, done);
}
static CIRCUITPY_DEFINE_ASYNC_FUN_OBJ_KW(async_i3c_i3c_readfrom_into_obj, 1,
    async_i3c_i3c_readfrom_into, async_i3c_i3c_operation_end, async_i3c_i3c_operation_cancel);

//|     async def writeto_then_readfrom(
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
//|         """Write to a dynamic address, send a repeated START, and read from it without an
//|         intervening STOP. The buffers may be the same object because the phases are sequential.
//|
//|         :param int address: 7-bit dynamic target address.
//|         :param ~circuitpython_typing.ReadableBuffer out_buffer: Bytes to write.
//|         :param ~circuitpython_typing.WriteableBuffer in_buffer: Buffer to read into.
//|         :param int out_start: Beginning of the output slice.
//|         :param int out_end: End of the output slice; by default, use ``len(out_buffer)``.
//|         :param int in_start: Beginning of the input slice.
//|         :param int in_end: End of the input slice; by default, use ``len(in_buffer)``."""
//|         ...
//|
static void *async_i3c_i3c_writeto_then_readfrom(circuitpy_async_flag_t *done, size_t n_args,
    const mp_obj_t *pos_args, mp_map_t *kw_args) {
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
    async_i3c_i3c_obj_t *self = locked_i3c(pos_args[0]);
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args - 1, pos_args + 1, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    size_t out_len, in_len;
    const uint8_t *out_data = buffer_slice(args[ARG_out_buffer].u_obj, args[ARG_out_start].u_int,
        args[ARG_out_end].u_int, MP_BUFFER_READ, &out_len);
    uint8_t *in_data = buffer_slice(args[ARG_in_buffer].u_obj, args[ARG_in_start].u_int,
        args[ARG_in_end].u_int, MP_BUFFER_WRITE, &in_len);
    mp_arg_validate_length_min(in_len, 1, MP_QSTR_in_buffer);
    return common_hal_async_i3c_i3c_write_read_start(self,
        mp_arg_validate_int_range(args[ARG_address].u_int, 0, 0x7f, MP_QSTR_address),
        out_data, out_len, in_data, in_len, false, done);
}
static CIRCUITPY_DEFINE_ASYNC_FUN_OBJ_KW(async_i3c_i3c_writeto_then_readfrom_obj, 2,
    async_i3c_i3c_writeto_then_readfrom, async_i3c_i3c_operation_end,
    async_i3c_i3c_operation_cancel);

static void validate_ccc(uint8_t command, uint8_t address) {
    bool direct = (command & 0x80) != 0;
    if (direct != (address != 0)) {
        mp_raise_ValueError(MP_ERROR_TEXT("Direct CCC requires address; broadcast CCC does not"));
    }
}

//|     async def ccc_write(
//|         self,
//|         command: int,
//|         buffer: ReadableBuffer = b"",
//|         *,
//|         address: Optional[int] = None,
//|         start: int = 0,
//|         end: int = sys.maxsize,
//|     ) -> None:
//|         """Send a broadcast or direct Common Command Code with an optional data payload.
//|
//|         ``address`` is required for a direct CCC (command bit 7 set) and must be omitted for
//|         a broadcast CCC.
//|
//|         :param int command: 8-bit CCC command code.
//|         :param ~circuitpython_typing.ReadableBuffer buffer: Payload bytes.
//|         :param Optional[int] address: 7-bit dynamic address for a direct CCC.
//|         :param int start: Beginning of the buffer slice.
//|         :param int end: End of the buffer slice; by default, use ``len(buffer)``."""
//|         ...
//|
static void *async_i3c_i3c_ccc_write(circuitpy_async_flag_t *done, size_t n_args,
    const mp_obj_t *pos_args, mp_map_t *kw_args) {
    enum { ARG_command, ARG_buffer, ARG_address, ARG_start, ARG_end };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_command, MP_ARG_REQUIRED | MP_ARG_INT },
        { MP_QSTR_buffer, MP_ARG_OBJ, {.u_obj = mp_const_empty_bytes} },
        { MP_QSTR_address, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_start, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 0} },
        { MP_QSTR_end, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = INT_MAX} },
    };
    async_i3c_i3c_obj_t *self = locked_i3c(pos_args[0]);
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args - 1, pos_args + 1, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    uint8_t command = mp_arg_validate_int_range(args[ARG_command].u_int, 0, 0xff, MP_QSTR_command);
    uint8_t address = args[ARG_address].u_obj == mp_const_none ? 0 : validate_address(args[ARG_address].u_obj);
    validate_ccc(command, address);
    size_t len;
    uint8_t *data = buffer_slice(args[ARG_buffer].u_obj, args[ARG_start].u_int,
        args[ARG_end].u_int, MP_BUFFER_READ, &len);
    return common_hal_async_i3c_i3c_ccc_write_start(self, command, address, data, len, done);
}
static CIRCUITPY_DEFINE_ASYNC_FUN_OBJ_KW(async_i3c_i3c_ccc_write_obj, 1, async_i3c_i3c_ccc_write,
    async_i3c_i3c_operation_end, async_i3c_i3c_operation_cancel);

//|     async def ccc_readinto(
//|         self,
//|         command: int,
//|         buffer: WriteableBuffer,
//|         *,
//|         address: Optional[int] = None,
//|         start: int = 0,
//|         end: int = sys.maxsize,
//|     ) -> None:
//|         """Send a Common Command Code and read its response into ``buffer[start:end]``.
//|
//|         :param int command: 8-bit CCC command code.
//|         :param ~circuitpython_typing.WriteableBuffer buffer: Response buffer; at least one byte.
//|         :param Optional[int] address: 7-bit dynamic address for a direct CCC.
//|         :param int start: Beginning of the buffer slice.
//|         :param int end: End of the buffer slice; by default, use ``len(buffer)``."""
//|         ...
//|
static void *async_i3c_i3c_ccc_readinto(circuitpy_async_flag_t *done, size_t n_args,
    const mp_obj_t *pos_args, mp_map_t *kw_args) {
    enum { ARG_command, ARG_buffer, ARG_address, ARG_start, ARG_end };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_command, MP_ARG_REQUIRED | MP_ARG_INT },
        { MP_QSTR_buffer, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_address, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_start, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 0} },
        { MP_QSTR_end, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = INT_MAX} },
    };
    async_i3c_i3c_obj_t *self = locked_i3c(pos_args[0]);
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args - 1, pos_args + 1, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    uint8_t command = mp_arg_validate_int_range(args[ARG_command].u_int, 0, 0xff, MP_QSTR_command);
    uint8_t address = args[ARG_address].u_obj == mp_const_none ? 0 : validate_address(args[ARG_address].u_obj);
    validate_ccc(command, address);
    size_t len;
    uint8_t *data = buffer_slice(args[ARG_buffer].u_obj, args[ARG_start].u_int,
        args[ARG_end].u_int, MP_BUFFER_WRITE, &len);
    mp_arg_validate_length_min(len, 1, MP_QSTR_buffer);
    return common_hal_async_i3c_i3c_ccc_read_start(self, command, address, data, len, done);
}
static CIRCUITPY_DEFINE_ASYNC_FUN_OBJ_KW(async_i3c_i3c_ccc_readinto_obj, 1,
    async_i3c_i3c_ccc_readinto, async_i3c_i3c_operation_end, async_i3c_i3c_operation_cancel);

//|     async def assign_dynamic_addresses(self) -> List[Target]:
//|         """Run ENTDAA and return the discovered targets.
//|
//|         Each `Target` contains its assigned dynamic address, PID, BCR and DCR. Use the dynamic
//|         address with the private transfer and direct CCC methods. Some Zephyr drivers perform
//|         ENTDAA during boot; on those drivers this returns the targets already assigned."""
//|         ...
//|
static void *async_i3c_i3c_assign_dynamic_addresses(circuitpy_async_flag_t *done, size_t n_args,
    const mp_obj_t *pos_args, mp_map_t *kw_args) {
    async_i3c_i3c_obj_t *self = locked_i3c(pos_args[0]);
    mp_arg_check_num(n_args - 1, kw_args->used, 0, 0, false);
    return common_hal_async_i3c_i3c_assign_dynamic_addresses_start(self, done);
}

static mp_obj_t async_i3c_i3c_assign_dynamic_addresses_end(mp_obj_t self_in, void *context,
    circuitpy_async_flag_t *done) {
    async_i3c_i3c_obj_t *self = MP_OBJ_TO_PTR(self_in);
    mp_negative_errno_t status = common_hal_async_i3c_i3c_finish(self, done);
    if (status != 0) {
        mp_raise_OSError(-status);
    }
    size_t count = common_hal_async_i3c_i3c_target_count(self);
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (size_t i = 0; i < count; i++) {
        async_i3c_target_info_t info;
        if (common_hal_async_i3c_i3c_target_info(self, i, &info)) {
            mp_obj_list_append(list, async_i3c_new_target(&info));
        }
    }
    return list;
}
static CIRCUITPY_DEFINE_ASYNC_FUN_OBJ_KW(async_i3c_i3c_assign_dynamic_addresses_obj, 1,
    async_i3c_i3c_assign_dynamic_addresses, async_i3c_i3c_assign_dynamic_addresses_end,
    async_i3c_i3c_operation_cancel);

//|     frequency: int
//|     """The configured I3C push-pull SCL frequency in Hertz."""
//|
static mp_obj_t async_i3c_i3c_get_frequency(mp_obj_t self_in) {
    async_i3c_i3c_obj_t *self = checked_i3c(self_in);
    return mp_obj_new_int_from_uint(common_hal_async_i3c_i3c_get_frequency(self));
}
MP_PROPERTY_GETTER_FN(async_i3c_i3c_frequency_obj, async_i3c_i3c_get_frequency);

//|     i2c_frequency: int
//|     """The configured SCL frequency for legacy I2C targets in Hertz."""
//|
static mp_obj_t async_i3c_i3c_get_i2c_frequency(mp_obj_t self_in) {
    async_i3c_i3c_obj_t *self = checked_i3c(self_in);
    return mp_obj_new_int_from_uint(common_hal_async_i3c_i3c_get_i2c_frequency(self));
}
MP_PROPERTY_GETTER_FN(async_i3c_i3c_i2c_frequency_obj, async_i3c_i3c_get_i2c_frequency);

//|     lock: Lock
//|     """The controller's asyncio lock.
//|
//|     For example::
//|
//|       async with i3c.lock:
//|           targets = await i3c.assign_dynamic_addresses()
//|           await i3c.writeto(targets[0].dynamic_address, b"\\x00")
//|     """
//|
//|
static mp_obj_t async_i3c_i3c_get_lock(mp_obj_t self_in) {
    async_i3c_i3c_obj_t *self = checked_i3c(self_in);
    return MP_OBJ_FROM_PTR(common_hal_async_i3c_i3c_get_lock(self));
}
MP_PROPERTY_GETTER_FN(async_i3c_i3c_lock_obj, async_i3c_i3c_get_lock);

static const mp_rom_map_elem_t async_i3c_i3c_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR_deinit), MP_ROM_PTR(&async_i3c_i3c_deinit_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&async_i3c_i3c_deinit_obj) },
    { MP_ROM_QSTR(MP_QSTR___enter__), MP_ROM_PTR(&default___enter___obj) },
    { MP_ROM_QSTR(MP_QSTR___exit__), MP_ROM_PTR(&default___exit___obj) },
    { MP_ROM_QSTR(MP_QSTR_writeto), MP_ROM_PTR(&async_i3c_i3c_writeto_obj) },
    { MP_ROM_QSTR(MP_QSTR_readfrom_into), MP_ROM_PTR(&async_i3c_i3c_readfrom_into_obj) },
    { MP_ROM_QSTR(MP_QSTR_writeto_then_readfrom), MP_ROM_PTR(&async_i3c_i3c_writeto_then_readfrom_obj) },
    { MP_ROM_QSTR(MP_QSTR_ccc_write), MP_ROM_PTR(&async_i3c_i3c_ccc_write_obj) },
    { MP_ROM_QSTR(MP_QSTR_ccc_readinto), MP_ROM_PTR(&async_i3c_i3c_ccc_readinto_obj) },
    { MP_ROM_QSTR(MP_QSTR_assign_dynamic_addresses), MP_ROM_PTR(&async_i3c_i3c_assign_dynamic_addresses_obj) },
    { MP_ROM_QSTR(MP_QSTR_frequency), MP_ROM_PTR(&async_i3c_i3c_frequency_obj) },
    { MP_ROM_QSTR(MP_QSTR_i2c_frequency), MP_ROM_PTR(&async_i3c_i3c_i2c_frequency_obj) },
    { MP_ROM_QSTR(MP_QSTR_lock), MP_ROM_PTR(&async_i3c_i3c_lock_obj) },
};
static MP_DEFINE_CONST_DICT(async_i3c_i3c_locals_dict, async_i3c_i3c_locals_dict_table);

MP_DEFINE_CONST_OBJ_TYPE(
    async_i3c_i3c_type,
    MP_QSTR_Controller,
    MP_TYPE_FLAG_HAS_SPECIAL_ACCESSORS,
    make_new, async_i3c_i3c_make_new,
    locals_dict, &async_i3c_i3c_locals_dict
    );
