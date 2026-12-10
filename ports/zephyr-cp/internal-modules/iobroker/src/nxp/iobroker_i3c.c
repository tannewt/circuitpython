// Select fixed NXP I3C controllers by their devicetree pinctrl package pins.
//
// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#include <errno.h>
#include <stddef.h>
#include <stdint.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/sys/util.h>

#include <iobroker/iobroker.h>

#include "iobroker_internal.h"

typedef struct {
    const struct device *dev;
    bool in_use;
} fixed_i3c_t;

#define FIXED_I3C_INIT(node_id) { DEVICE_DT_GET(node_id), false },
static fixed_i3c_t fixed_i3c[] = {
    DT_FOREACH_STATUS_OKAY(nxp_mcux_i3c, FIXED_I3C_INIT)
    {
        NULL, false
    },
};

typedef struct {
    uint16_t sda_pad;
    uint16_t scl_pad;
    bool sda_found;
    bool scl_found;
} pin_match_t;

static void note_pinctrl_pin(pin_match_t *match, uint32_t encoded_pin) {
    // N9X_MUX() encodes the GPIO port and pin in bits 28 and 22 respectively.
    uint8_t port = (encoded_pin >> 28) & 0xf;
    gpio_pin_t pin = (encoded_pin >> 22) & 0x3f;
    uint16_t soc_pad = (uint16_t)port * 32 + pin;
    if (soc_pad == match->sda_pad) {
        match->sda_found = true;
    }
    if (soc_pad == match->scl_pad) {
        match->scl_found = true;
    }
}

#define NOTE_PINMUX_PIN(group, prop, idx) \
    note_pinctrl_pin(&match, DT_PROP_BY_IDX(group, prop, idx));
#define NOTE_PINMUX_GROUP(group) \
    DT_FOREACH_PROP_ELEM(group, pinmux, NOTE_PINMUX_PIN)
#define MATCH_PINMUX(node_id) \
    DT_FOREACH_CHILD(DT_PHANDLE(node_id, pinctrl_0), NOTE_PINMUX_GROUP)

#define TRY_FIXED_I3C(node_id) \
    do { \
        if (*dev_out == NULL && DT_NODE_HAS_PROP(node_id, pinctrl_0)) { \
            pin_match_t match = { sda_pad, scl_pad, false, false }; \
            MATCH_PINMUX(node_id); \
            if (match.sda_found && match.scl_found && device_is_ready(DEVICE_DT_GET(node_id))) { \
                if (fixed_i3c[i].in_use) { \
                    return -ENODEV; \
                } \
                fixed_i3c[i].in_use = true; \
                *dev_out = fixed_i3c[i].dev; \
            } \
        } \
        i++; \
    } while (0)

int iobroker_i3c_allocate(package_pin_t sda, package_pin_t scl,
    const struct device **dev_out) {
    uint16_t sda_pad;
    uint16_t scl_pad;
    if (iobroker_package_pin_soc_pad(sda, &sda_pad) < 0 ||
        iobroker_package_pin_soc_pad(scl, &scl_pad) < 0) {
        return -EINVAL;
    }
    *dev_out = NULL;
    size_t i = 0;
    DT_FOREACH_STATUS_OKAY(nxp_mcux_i3c, TRY_FIXED_I3C);
    if (*dev_out != NULL) {
        return 0;
    }
    return ARRAY_SIZE(fixed_i3c) == 1 ? -ENODEV : -EINVAL;
}

bool iobroker_release(const struct device *dev) {
    for (size_t i = 0; i < ARRAY_SIZE(fixed_i3c); i++) {
        if (fixed_i3c[i].dev == dev) {
            fixed_i3c[i].in_use = false;
            return true;
        }
    }
    return false;
}
