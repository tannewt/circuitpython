// Fixed peripheral allocation for native_sim's emulated buses.
//
// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
// SPDX-License-Identifier: MIT

#include <errno.h>
#include <stdbool.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>

#include <iobroker/iobroker.h>

#include "iobroker_internal.h"

#if DT_HAS_COMPAT_STATUS_OKAY(adafruit_i3c_emul)
#define EMUL_I3C DEVICE_DT_GET_ONE(adafruit_i3c_emul)
static bool emul_i3c_in_use;
#endif

#if DT_HAS_COMPAT_STATUS_OKAY(zephyr_spi_emul_controller)
#define EMUL_SPI DEVICE_DT_GET_ONE(zephyr_spi_emul_controller)
static bool emul_spi_in_use;
#endif

#if DT_HAS_COMPAT_STATUS_OKAY(adafruit_i3c_emul)
int iobroker_i3c_allocate(package_pin_t sda, package_pin_t scl, const struct device **dev_out) {
    // native_sim has no pin routing: any pins select the emulated controller.
    (void)sda;
    (void)scl;
    if (emul_i3c_in_use) {
        return -ENODEV;
    }
    emul_i3c_in_use = true;
    *dev_out = EMUL_I3C;
    return 0;
}
#endif

#if DT_HAS_COMPAT_STATUS_OKAY(zephyr_spi_emul_controller)
int iobroker_spi_allocate(package_pin_t clock, package_pin_t mosi,
    package_pin_t miso, const struct device **dev_out) {
    // native_sim has no pin routing: any pins select the emulated controller.
    (void)clock;
    (void)mosi;
    (void)miso;
    if (emul_spi_in_use) {
        return -ENODEV;
    }
    emul_spi_in_use = true;
    *dev_out = EMUL_SPI;
    return 0;
}
#endif

bool iobroker_release(const struct device *dev) {
    #if DT_HAS_COMPAT_STATUS_OKAY(adafruit_i3c_emul)
    if (dev == EMUL_I3C) {
        emul_i3c_in_use = false;
        return true;
    }
    #endif
    #if DT_HAS_COMPAT_STATUS_OKAY(zephyr_spi_emul_controller)
    if (dev == EMUL_SPI) {
        emul_spi_in_use = false;
        return true;
    }
    #endif
    return false;
}
