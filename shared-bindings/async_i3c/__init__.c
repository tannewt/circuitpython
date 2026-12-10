// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#include "py/obj.h"
#include "py/runtime.h"

#include "shared-bindings/async_i3c/Controller.h"
#include "shared-bindings/async_i3c/Target.h"
#include "supervisor/shared/awaitable.h"

//| """I3C controller transfers for asyncio
//|
//| `async_i3c.Controller` supports private SDR transfers, Common Command Codes and dynamic address
//| assignment. While a driver-backed transfer runs, other asyncio tasks can run too.
//|
//| .. code-block:: python
//|
//|     import asyncio
//|     import board
//|     import async_i3c
//|
//|     async def main():
//|         i3c = async_i3c.Controller(board.SCL, board.SDA)
//|         async with i3c.lock:
//|             targets = await i3c.assign_dynamic_addresses()
//|             if targets:
//|                 response = bytearray(2)
//|                 await i3c.ccc_readinto(0x90, response,
//|                     address=targets[0].dynamic_address)  # GETSTATUS
//|
//|     asyncio.run(main())
//| """
//|
//|
//| class Lock:
//|     """A bus lock for asyncio code, used as ``async with bus.lock:``."""
//|
//|     async def __aenter__(self) -> Lock:
//|         """Wait for the lock and take it."""
//|         ...
//|
//|     def __aexit__(self) -> None:
//|         """Hand the lock to the next task waiting, or release it."""
//|         ...
//|
//|

static const mp_rom_map_elem_t async_i3c_module_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_async_i3c) },
    { MP_ROM_QSTR(MP_QSTR_Controller), MP_ROM_PTR(&async_i3c_i3c_type) },
    { MP_ROM_QSTR(MP_QSTR_Target), MP_ROM_PTR(&async_i3c_target_type) },
    { MP_ROM_QSTR(MP_QSTR_Lock), MP_ROM_PTR(&circuitpy_async_lock_type) },
};
static MP_DEFINE_CONST_DICT(async_i3c_module_globals, async_i3c_module_globals_table);

const mp_obj_module_t async_i3c_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&async_i3c_module_globals,
};
MP_REGISTER_MODULE(MP_QSTR_async_i3c, async_i3c_module);
