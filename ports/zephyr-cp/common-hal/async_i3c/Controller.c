// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#include "shared-bindings/async_i3c/Controller.h"

#include <errno.h>
#include <string.h>

#include <iobroker/iobroker.h>
#include <zephyr/kernel.h>

#include "bindings/zephyr_kernel/__init__.h"
#include "supervisor/port.h"

static mp_negative_errno_t convert_error(int result) {
    if (result >= 0) {
        return 0;
    }
    switch (result) {
        case -EINVAL:
            return -MP_EINVAL;
        case -ENOMEM:
            return -MP_ENOMEM;
        case -ENODEV:
        case -ENXIO:
            return -MP_ENODEV;
        case -EBUSY:
            return -MP_EBUSY;
        case -ETIMEDOUT:
            return -MP_ETIMEDOUT;
        case -ENOSYS:
        case -ENOTSUP:
            return -MP_EOPNOTSUPP;
        default:
            return -MP_EIO;
    }
}

static void update_cached_configuration(async_i3c_i3c_obj_t *self) {
    struct i3c_config_controller config;
    if (i3c_config_get_controller(self->i3c_device, &config) == 0) {
        self->frequency = config.scl.i3c;
        self->i2c_frequency = config.scl.i2c;
    }
}

void common_hal_async_i3c_i3c_construct_from_device(async_i3c_i3c_obj_t *self,
    const struct device *i3c_device) {
    circuitpy_async_lock_init(&self->lock);
    self->i3c_device = i3c_device;
    self->dynamic = false;
    self->scl = NULL;
    self->sda = NULL;
    self->frequency = ASYNC_I3C_DEFAULT_FREQUENCY;
    self->i2c_frequency = ASYNC_I3C_DEFAULT_I2C_FREQUENCY;
    self->done = NULL;
    self->result = 0;
    self->present = false;
    update_cached_configuration(self);
}

void common_hal_async_i3c_i3c_construct(async_i3c_i3c_obj_t *self, const mcu_pin_obj_t *scl,
    const mcu_pin_obj_t *sda, uint32_t frequency, uint32_t i2c_frequency, uint32_t timeout_ms) {
    ARG_UNUSED(timeout_ms);
    const struct device *dev = NULL;
    int ret = iobroker_i3c_allocate(sda->package_pin, scl->package_pin, &dev);
    if (ret < 0) {
        raise_zephyr_error(ret);
    }

    common_hal_async_i3c_i3c_construct_from_device(self, dev);
    self->dynamic = true;
    self->scl = scl;
    self->sda = sda;

    int init_ret = device_init(dev);
    if (init_ret < 0 && init_ret != -EALREADY) {
        common_hal_async_i3c_i3c_deinit(self);
        raise_zephyr_error(init_ret);
    }

    struct i3c_config_controller config;
    memset(&config, 0, sizeof(config));
    (void)i3c_config_get_controller(dev, &config);
    config.is_secondary = false;
    config.scl.i3c = frequency;
    config.scl.i2c = i2c_frequency;
    int config_ret = i3c_configure_controller(dev, &config);
    if (config_ret < 0) {
        common_hal_async_i3c_i3c_deinit(self);
        raise_zephyr_error(config_ret);
    }
    self->frequency = frequency;
    self->i2c_frequency = i2c_frequency;
}

bool common_hal_async_i3c_i3c_deinited(async_i3c_i3c_obj_t *self) {
    return self->i3c_device == NULL;
}

static void wait_done(async_i3c_i3c_obj_t *self) {
    if (self->done == NULL) {
        return;
    }
    while (!CIRCUITPY_ASYNC_FLAG_IS_SET(self->done)) {
        port_task_sleep_ms(1);
    }
    (void)common_hal_async_i3c_i3c_finish(self, self->done);
}

void common_hal_async_i3c_i3c_deinit(async_i3c_i3c_obj_t *self) {
    if (common_hal_async_i3c_i3c_deinited(self)) {
        return;
    }
    circuitpy_async_lock_deinit(&self->lock);
    wait_done(self);
    // A fixed devicetree controller remains initialized for the next program.
    if (!self->dynamic) {
        circuitpy_async_lock_init(&self->lock);
        return;
    }
    (void)iobroker_release(self->i3c_device);
    self->i3c_device = NULL;
    self->scl = NULL;
    self->sda = NULL;
}

void common_hal_async_i3c_i3c_mark_deinit(async_i3c_i3c_obj_t *self) {
    if (self->dynamic) {
        self->i3c_device = NULL;
    }
}

uint32_t common_hal_async_i3c_i3c_get_frequency(async_i3c_i3c_obj_t *self) {
    update_cached_configuration(self);
    return self->frequency;
}

uint32_t common_hal_async_i3c_i3c_get_i2c_frequency(async_i3c_i3c_obj_t *self) {
    update_cached_configuration(self);
    return self->i2c_frequency;
}

circuitpy_async_lock_obj_t *common_hal_async_i3c_i3c_get_lock(async_i3c_i3c_obj_t *self) {
    return &self->lock;
}

static void transfer_done(const struct device *dev, int result, void *userdata) {
    ARG_UNUSED(dev);
    async_i3c_i3c_obj_t *self = userdata;
    self->result = convert_error(result);
    CIRCUITPY_ASYNC_FLAG_SET(self->done);
    port_wake_main_task_from_isr();
}

static circuitpy_async_flag_t *start_operation(async_i3c_i3c_obj_t *self,
    circuitpy_async_flag_t *done) {
    wait_done(self);
    CIRCUITPY_ASYNC_FLAG_INIT(done);
    self->done = done;
    self->result = 0;
    return done;
}

static void synchronous_result(async_i3c_i3c_obj_t *self, int result,
    circuitpy_async_flag_t *done) {
    self->result = convert_error(result);
    CIRCUITPY_ASYNC_FLAG_SET(done);
}

static void start_native_transfer(async_i3c_i3c_obj_t *self, uint8_t address, uint8_t num_msgs,
    circuitpy_async_flag_t *done) {
    struct i3c_device_desc *target = i3c_dev_list_i3c_addr_find(self->i3c_device, address);
    if (target == NULL) {
        synchronous_result(self, -ENODEV, done);
        return;
    }

    int ret = -ENOSYS;
    #if defined(CONFIG_I3C_CALLBACK)
    if (DEVICE_API_GET(i3c, self->i3c_device)->i3c_xfers_cb != NULL) {
        ret = i3c_transfer_cb(target, self->messages, num_msgs, transfer_done, self);
    }
    #endif
    if (ret == -ENOSYS) {
        ret = i3c_transfer(target, self->messages, num_msgs);
        synchronous_result(self, ret, done);
    } else if (ret < 0) {
        synchronous_result(self, ret, done);
    }
}

static void start_legacy_transfer(async_i3c_i3c_obj_t *self, uint8_t address, uint8_t num_msgs,
    circuitpy_async_flag_t *done) {
    // Zephyr's I3C controller API embeds the I2C API. Its I2C transfer entry point is
    // synchronous even when native I3C transfers have callback support.
    int ret = i2c_transfer(self->i3c_device, self->i2c_messages, num_msgs, address);
    synchronous_result(self, ret, done);
}

void *common_hal_async_i3c_i3c_write_start(async_i3c_i3c_obj_t *self, uint8_t address,
    const uint8_t *data, size_t len, bool i2c, circuitpy_async_flag_t *done) {
    start_operation(self, done);
    if (i2c && len == 0) {
        // A zero-length legacy write is also how busio.I2C probes an address.
        self->i2c_messages[0] = (struct i2c_msg) {
            .buf = NULL, .len = 0, .flags = I2C_MSG_WRITE | I2C_MSG_STOP,
        };
        int ret = i2c_transfer(self->i3c_device, self->i2c_messages, 1, address);
        self->present = ret == 0;
        synchronous_result(self, self->present ? 0 : -ENODEV, done);
        return NULL;
    }
    if (!i2c && len == 0) {
        CIRCUITPY_ASYNC_FLAG_SET(done);
        return NULL;
    }
    if (i2c) {
        self->i2c_messages[0] = (struct i2c_msg) {
            .buf = (uint8_t *)data, .len = len, .flags = I2C_MSG_WRITE | I2C_MSG_STOP,
        };
        start_legacy_transfer(self, address, 1, done);
    } else {
        self->messages[0] = (struct i3c_msg) {
            .buf = (uint8_t *)data, .len = len, .flags = I3C_MSG_WRITE | I3C_MSG_STOP,
        };
        start_native_transfer(self, address, 1, done);
    }
    return NULL;
}

void *common_hal_async_i3c_i3c_read_start(async_i3c_i3c_obj_t *self, uint8_t address,
    uint8_t *data, size_t len, bool i2c, circuitpy_async_flag_t *done) {
    start_operation(self, done);
    if (i2c) {
        self->i2c_messages[0] = (struct i2c_msg) {
            .buf = data, .len = len, .flags = I2C_MSG_READ | I2C_MSG_STOP,
        };
        start_legacy_transfer(self, address, 1, done);
    } else {
        self->messages[0] = (struct i3c_msg) {
            .buf = data, .len = len, .flags = I3C_MSG_READ | I3C_MSG_STOP,
        };
        start_native_transfer(self, address, 1, done);
    }
    return NULL;
}

void *common_hal_async_i3c_i3c_write_read_start(async_i3c_i3c_obj_t *self, uint8_t address,
    const uint8_t *out_data, size_t out_len, uint8_t *in_data, size_t in_len, bool i2c,
    circuitpy_async_flag_t *done) {
    start_operation(self, done);
    if (i2c) {
        self->i2c_messages[0] = (struct i2c_msg) {
            .buf = (uint8_t *)out_data, .len = out_len, .flags = I2C_MSG_WRITE,
        };
        self->i2c_messages[1] = (struct i2c_msg) {
            .buf = in_data, .len = in_len, .flags = I2C_MSG_RESTART | I2C_MSG_READ | I2C_MSG_STOP,
        };
        start_legacy_transfer(self, address, 2, done);
    } else {
        self->messages[0] = (struct i3c_msg) {
            .buf = (uint8_t *)out_data, .len = out_len, .flags = I3C_MSG_WRITE,
        };
        self->messages[1] = (struct i3c_msg) {
            .buf = in_data, .len = in_len, .flags = I3C_MSG_RESTART | I3C_MSG_READ | I3C_MSG_STOP,
        };
        start_native_transfer(self, address, 2, done);
    }
    return NULL;
}

void *common_hal_async_i3c_i3c_probe_start(async_i3c_i3c_obj_t *self, uint8_t address,
    circuitpy_async_flag_t *done) {
    start_operation(self, done);
    self->i2c_messages[0] = (struct i2c_msg) {
        .buf = NULL, .len = 0, .flags = I2C_MSG_WRITE | I2C_MSG_STOP,
    };
    int ret = i2c_transfer(self->i3c_device, self->i2c_messages, 1, address);
    self->present = ret == 0;
    // Probe reports absence rather than raising it.
    synchronous_result(self, 0, done);
    return NULL;
}

static void start_ccc(async_i3c_i3c_obj_t *self, uint8_t command, uint8_t address,
    uint8_t *data, size_t len, bool read, circuitpy_async_flag_t *done) {
    start_operation(self, done);
    memset(&self->ccc, 0, sizeof(self->ccc));
    memset(&self->ccc_target, 0, sizeof(self->ccc_target));
    self->ccc.ccc.id = command;
    if (address == 0) {
        self->ccc.ccc.data = data;
        self->ccc.ccc.data_len = len;
    } else {
        self->ccc_target.addr = address;
        self->ccc_target.rnw = read;
        self->ccc_target.data = data;
        self->ccc_target.data_len = len;
        self->ccc.targets.payloads = &self->ccc_target;
        self->ccc.targets.num_targets = 1;
    }

    int ret = -ENOSYS;
    #if defined(CONFIG_I3C_CALLBACK)
    if (DEVICE_API_GET(i3c, self->i3c_device)->do_ccc_cb != NULL) {
        ret = i3c_do_ccc_cb(self->i3c_device, &self->ccc, transfer_done, self);
    }
    #endif
    if (ret == -ENOSYS) {
        ret = i3c_do_ccc(self->i3c_device, &self->ccc);
        synchronous_result(self, ret, done);
    } else if (ret < 0) {
        synchronous_result(self, ret, done);
    }
}

void *common_hal_async_i3c_i3c_ccc_write_start(async_i3c_i3c_obj_t *self, uint8_t command,
    uint8_t address, const uint8_t *data, size_t len, circuitpy_async_flag_t *done) {
    start_ccc(self, command, address, (uint8_t *)data, len, false, done);
    return NULL;
}

void *common_hal_async_i3c_i3c_ccc_read_start(async_i3c_i3c_obj_t *self, uint8_t command,
    uint8_t address, uint8_t *data, size_t len, circuitpy_async_flag_t *done) {
    start_ccc(self, command, address, data, len, true, done);
    return NULL;
}

void *common_hal_async_i3c_i3c_assign_dynamic_addresses_start(async_i3c_i3c_obj_t *self,
    circuitpy_async_flag_t *done) {
    start_operation(self, done);
    // Many Zephyr controller drivers assign addresses during initialization. Preserve and return
    // those descriptors; running ENTDAA a second time would reject already-assigned targets.
    struct i3c_device_desc *target;
    bool have_dynamic = false;
    I3C_BUS_FOR_EACH_I3CDEV(self->i3c_device, target) {
        if (target->dynamic_addr != 0) {
            have_dynamic = true;
            break;
        }
    }
    synchronous_result(self, have_dynamic ? 0 : i3c_do_daa(self->i3c_device), done);
    return NULL;
}

mp_negative_errno_t common_hal_async_i3c_i3c_finish(async_i3c_i3c_obj_t *self,
    circuitpy_async_flag_t *done) {
    if (self->done != done) {
        return 0;
    }
    self->done = NULL;
    return self->result;
}

void common_hal_async_i3c_i3c_cancel(async_i3c_i3c_obj_t *self, circuitpy_async_flag_t *done) {
    if (self->done == done) {
        wait_done(self);
    }
}

bool common_hal_async_i3c_i3c_probe_present(async_i3c_i3c_obj_t *self) {
    return self->present;
}

size_t common_hal_async_i3c_i3c_target_count(async_i3c_i3c_obj_t *self) {
    size_t count = 0;
    struct i3c_device_desc *target;
    I3C_BUS_FOR_EACH_I3CDEV(self->i3c_device, target) {
        if (target->dynamic_addr != 0) {
            count++;
        }
    }
    return count;
}

bool common_hal_async_i3c_i3c_target_info(async_i3c_i3c_obj_t *self, size_t index,
    async_i3c_target_info_t *info) {
    struct i3c_device_desc *target;
    I3C_BUS_FOR_EACH_I3CDEV(self->i3c_device, target) {
        if (target->dynamic_addr == 0) {
            continue;
        }
        if (index-- != 0) {
            continue;
        }
        info->dynamic_address = target->dynamic_addr;
        info->static_address = target->static_addr;
        info->pid = target->pid;
        info->bcr = target->bcr;
        info->dcr = target->dcr;
        return true;
    }
    return false;
}
