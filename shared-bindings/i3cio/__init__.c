// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#include "py/obj.h"
#include "py/runtime.h"

#include "shared-bindings/i3cio/Controller.h"

//| """I2C-compatible access to legacy targets on an I3C controller
//|
//| `i3cio.Controller` has the same methods as `busio.I2C`, so it can be passed to existing I2C device
//| drivers. Native I3C transfers and management commands are provided by `async_i3c` instead.
//|
//| .. code-block:: python
//|
//|     import board
//|     import i3cio
//|
//|     with i3cio.Controller(board.SCL, board.SDA, frequency=100000) as i2c:
//|         while not i2c.try_lock():
//|             pass
//|         try:
//|             print(i2c.scan())
//|         finally:
//|             i2c.unlock()
//| """

static const mp_rom_map_elem_t i3cio_module_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_i3cio) },
    { MP_ROM_QSTR(MP_QSTR_Controller), MP_ROM_PTR(&i3cio_i3c_type) },
};
static MP_DEFINE_CONST_DICT(i3cio_module_globals, i3cio_module_globals_table);

const mp_obj_module_t i3cio_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&i3cio_module_globals,
};
MP_REGISTER_MODULE(MP_QSTR_i3cio, i3cio_module);
