// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#include "py/objproperty.h"
#include "py/runtime.h"

#include "shared-bindings/async_i3c/Target.h"

//| class Target:
//|     """An I3C target discovered by `Controller.assign_dynamic_addresses`."""
//|

//|     dynamic_address: int
//|     """The 7-bit dynamic address assigned by ENTDAA."""
//|
static mp_obj_t async_i3c_target_get_dynamic_address(mp_obj_t self_in) {
    async_i3c_target_obj_t *self = MP_OBJ_TO_PTR(self_in);
    return MP_OBJ_NEW_SMALL_INT(self->dynamic_address);
}
MP_PROPERTY_GETTER_FN(async_i3c_target_dynamic_address_obj, async_i3c_target_get_dynamic_address);

//|     static_address: int
//|     """The target's 7-bit static address, or zero when none is known."""
//|
static mp_obj_t async_i3c_target_get_static_address(mp_obj_t self_in) {
    async_i3c_target_obj_t *self = MP_OBJ_TO_PTR(self_in);
    return MP_OBJ_NEW_SMALL_INT(self->static_address);
}
MP_PROPERTY_GETTER_FN(async_i3c_target_static_address_obj, async_i3c_target_get_static_address);

//|     pid: int
//|     """The target's 48-bit Provisioned ID."""
//|
static mp_obj_t async_i3c_target_get_pid(mp_obj_t self_in) {
    async_i3c_target_obj_t *self = MP_OBJ_TO_PTR(self_in);
    return mp_obj_new_int_from_ull(self->pid);
}
MP_PROPERTY_GETTER_FN(async_i3c_target_pid_obj, async_i3c_target_get_pid);

//|     bcr: int
//|     """The target's Bus Characteristics Register."""
//|
static mp_obj_t async_i3c_target_get_bcr(mp_obj_t self_in) {
    async_i3c_target_obj_t *self = MP_OBJ_TO_PTR(self_in);
    return MP_OBJ_NEW_SMALL_INT(self->bcr);
}
MP_PROPERTY_GETTER_FN(async_i3c_target_bcr_obj, async_i3c_target_get_bcr);

//|     dcr: int
//|     """The target's Device Characteristics Register."""
//|
//|
static mp_obj_t async_i3c_target_get_dcr(mp_obj_t self_in) {
    async_i3c_target_obj_t *self = MP_OBJ_TO_PTR(self_in);
    return MP_OBJ_NEW_SMALL_INT(self->dcr);
}
MP_PROPERTY_GETTER_FN(async_i3c_target_dcr_obj, async_i3c_target_get_dcr);

static const mp_rom_map_elem_t async_i3c_target_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR_dynamic_address), MP_ROM_PTR(&async_i3c_target_dynamic_address_obj) },
    { MP_ROM_QSTR(MP_QSTR_static_address), MP_ROM_PTR(&async_i3c_target_static_address_obj) },
    { MP_ROM_QSTR(MP_QSTR_pid), MP_ROM_PTR(&async_i3c_target_pid_obj) },
    { MP_ROM_QSTR(MP_QSTR_bcr), MP_ROM_PTR(&async_i3c_target_bcr_obj) },
    { MP_ROM_QSTR(MP_QSTR_dcr), MP_ROM_PTR(&async_i3c_target_dcr_obj) },
};
static MP_DEFINE_CONST_DICT(async_i3c_target_locals_dict, async_i3c_target_locals_dict_table);

MP_DEFINE_CONST_OBJ_TYPE(
    async_i3c_target_type,
    MP_QSTR_Target,
    MP_TYPE_FLAG_HAS_SPECIAL_ACCESSORS,
    locals_dict, &async_i3c_target_locals_dict
    );

mp_obj_t async_i3c_new_target(const async_i3c_target_info_t *info) {
    async_i3c_target_obj_t *target = mp_obj_malloc(async_i3c_target_obj_t, &async_i3c_target_type);
    target->dynamic_address = info->dynamic_address;
    target->static_address = info->static_address;
    target->pid = info->pid;
    target->bcr = info->bcr;
    target->dcr = info->dcr;
    return MP_OBJ_FROM_PTR(target);
}
