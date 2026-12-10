// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#pragma once

#include "py/obj.h"
#include "shared-bindings/async_i3c/Controller.h"

extern const mp_obj_type_t async_i3c_target_type;

typedef struct {
    mp_obj_base_t base;
    uint8_t dynamic_address;
    uint8_t static_address;
    uint8_t bcr;
    uint8_t dcr;
    uint64_t pid;
} async_i3c_target_obj_t;

mp_obj_t async_i3c_new_target(const async_i3c_target_info_t *info);
