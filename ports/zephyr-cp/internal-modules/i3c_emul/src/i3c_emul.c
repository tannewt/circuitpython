// i3c_emul: emulated I3C controller with an LPS28DFW target for native_sim.
//
// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
// SPDX-License-Identifier: MIT

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/i3c.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#if defined(CONFIG_TRACING_PERFETTO)
#include "perfetto_encoder.h"
#endif

#define DT_DRV_COMPAT adafruit_i3c_emul

#define LPS28DFW_REGISTER_COUNT 256
#define LPS28DFW_CTRL_REG2 0x11
#define LPS28DFW_CTRL_REG2_SWRESET BIT(2)
#define LPS28DFW_WHO_AM_I 0x0f
#define LPS28DFW_WHO_AM_I_VALUE 0xb4
#define LPS28DFW_STATUS 0x27
#define LPS28DFW_PRESS_OUT_XL 0x28
#define LPS28DFW_TEMP_OUT_L 0x2b

#define LPS28DFW_MAX_READ_LENGTH 256
#define LPS28DFW_MAX_WRITE_LENGTH 256
#define LPS28DFW_BCR 0
#define LPS28DFW_DCR 0

struct lps28dfw_emul {
    uint8_t registers[LPS28DFW_REGISTER_COUNT];
    uint8_t register_pointer;
};

struct i3c_emul_data {
    struct i3c_driver_data common;
    struct k_mutex lock;
    struct lps28dfw_emul sensor;
    bool scl;
    bool sda;
    bool trace_described;
};

struct i3c_emul_config {
    struct i3c_driver_config common;
};

#if defined(CONFIG_TRACING_PERFETTO)

// Keep this range clear of the Zephyr, CircuitPython and PWM emulator tracks.
#define I3C_EMUL_GROUP_TRACK_UUID 0x60000000ULL
#define I3C_EMUL_SCL_TRACK_UUID (I3C_EMUL_GROUP_TRACK_UUID + 1)
#define I3C_EMUL_SDA_TRACK_UUID (I3C_EMUL_GROUP_TRACK_UUID + 2)

static void trace_init(struct i3c_emul_data *data) {
    if (data->trace_described || !perfetto_start()) {
        return;
    }
    perfetto_emit_track_descriptor(I3C_EMUL_GROUP_TRACK_UUID,
        perfetto_get_trace_uuid(), "I3C");
    perfetto_emit_counter_track_descriptor(I3C_EMUL_SCL_TRACK_UUID,
        I3C_EMUL_GROUP_TRACK_UUID, "i3c.scl", PERFETTO_COUNTER_UNIT_COUNT);
    perfetto_emit_counter_track_descriptor(I3C_EMUL_SDA_TRACK_UUID,
        I3C_EMUL_GROUP_TRACK_UUID, "i3c.sda", PERFETTO_COUNTER_UNIT_COUNT);
    perfetto_emit_counter(I3C_EMUL_SCL_TRACK_UUID, data->scl);
    perfetto_emit_counter(I3C_EMUL_SDA_TRACK_UUID, data->sda);
    data->trace_described = true;
}

static void trace_set_line(struct i3c_emul_data *data, bool scl, bool high) {
    trace_init(data);
    bool *old_state = scl ? &data->scl : &data->sda;
    if (*old_state == high) {
        return;
    }
    *old_state = high;
    perfetto_emit_counter(scl ? I3C_EMUL_SCL_TRACK_UUID : I3C_EMUL_SDA_TRACK_UUID, high);
}

#else

static void trace_init(struct i3c_emul_data *data) {
    ARG_UNUSED(data);
}

static void trace_set_line(struct i3c_emul_data *data, bool scl, bool high) {
    ARG_UNUSED(data);
    ARG_UNUSED(scl);
    ARG_UNUSED(high);
}

#endif // CONFIG_TRACING_PERFETTO

static void trace_start(struct i3c_emul_data *data) {
    trace_init(data);
    // This also produces a repeated START when a transfer is already active.
    trace_set_line(data, false, true);
    trace_set_line(data, true, true);
    trace_set_line(data, false, false);
    trace_set_line(data, true, false);
}

static void trace_stop(struct i3c_emul_data *data) {
    trace_set_line(data, false, false);
    trace_set_line(data, true, true);
    trace_set_line(data, false, true);
}

static void trace_bit(struct i3c_emul_data *data, bool high) {
    trace_set_line(data, false, high);
    trace_set_line(data, true, true);
    trace_set_line(data, true, false);
}

static void trace_ack(struct i3c_emul_data *data, bool acknowledged) {
    trace_bit(data, !acknowledged);
    // Both controller and target release SDA between bit cells.
    trace_set_line(data, false, true);
}

static void trace_byte(struct i3c_emul_data *data, uint8_t value, bool acknowledged) {
    for (int bit = 7; bit >= 0; bit--) {
        trace_bit(data, (value & BIT(bit)) != 0);
    }
    trace_ack(data, acknowledged);
}

static void trace_address(struct i3c_emul_data *data, uint8_t address, bool read,
    bool acknowledged) {
    trace_byte(data, (address << 1) | read, acknowledged);
}

static void trace_data(struct i3c_emul_data *data, const uint8_t *buffer, size_t length,
    bool read) {
    for (size_t i = 0; i < length; i++) {
        trace_byte(data, buffer[i], !read || i + 1 < length);
    }
}

static void lps28dfw_reset(struct lps28dfw_emul *sensor) {
    memset(sensor, 0, sizeof(*sensor));
    sensor->registers[LPS28DFW_WHO_AM_I] = LPS28DFW_WHO_AM_I_VALUE;
    // Pressure and temperature data are always ready.
    sensor->registers[LPS28DFW_STATUS] = BIT(0) | BIT(1);
    // 1000 hPa at 4096 LSB/hPa = 0x3e8000.
    sensor->registers[LPS28DFW_PRESS_OUT_XL] = 0x00;
    sensor->registers[LPS28DFW_PRESS_OUT_XL + 1] = 0x80;
    sensor->registers[LPS28DFW_PRESS_OUT_XL + 2] = 0x3e;
    // 25 degrees C at 100 LSB/degree C = 0x09c4.
    sensor->registers[LPS28DFW_TEMP_OUT_L] = 0xc4;
    sensor->registers[LPS28DFW_TEMP_OUT_L + 1] = 0x09;
}

static bool lps28dfw_register_read_only(uint8_t address) {
    return address == LPS28DFW_WHO_AM_I || address == LPS28DFW_STATUS ||
           (address >= LPS28DFW_PRESS_OUT_XL && address <= LPS28DFW_TEMP_OUT_L + 1);
}

static void lps28dfw_write(struct lps28dfw_emul *sensor, const uint8_t *buffer, size_t length) {
    if (length == 0) {
        return;
    }
    sensor->register_pointer = buffer[0];
    for (size_t i = 1; i < length; i++) {
        uint8_t address = sensor->register_pointer++;
        if (!lps28dfw_register_read_only(address)) {
            sensor->registers[address] = buffer[i];
        }
    }
    // The real sensor acknowledges the write and then clears SWRESET itself.
    if ((sensor->registers[LPS28DFW_CTRL_REG2] & LPS28DFW_CTRL_REG2_SWRESET) != 0) {
        lps28dfw_reset(sensor);
    }
}

static void lps28dfw_read(struct lps28dfw_emul *sensor, uint8_t *buffer, size_t length) {
    for (size_t i = 0; i < length; i++) {
        buffer[i] = sensor->registers[sensor->register_pointer++];
    }
}

static struct i3c_device_desc *find_target(const struct device *dev, uint8_t address) {
    struct i3c_device_desc *target;
    I3C_BUS_FOR_EACH_I3CDEV(dev, target) {
        if (target->dynamic_addr == address ||
            (target->dynamic_addr == 0 && target->static_addr == address)) {
            return target;
        }
    }
    return NULL;
}

static int i3c_emul_i3c_transfer(const struct device *dev, struct i3c_device_desc *target,
    struct i3c_msg *messages, uint8_t message_count) {
    struct i3c_emul_data *data = dev->data;
    int result = 0;

    if (message_count == 0) {
        return 0;
    }
    k_mutex_lock(&data->lock, K_FOREVER);
    trace_start(data);
    bool broadcast = (messages[0].flags & I3C_MSG_NBCH) == 0;
    if (broadcast) {
        trace_address(data, I3C_BROADCAST_ADDR, false, true);
    }

    bool present = find_target(dev, target->dynamic_addr) == target;
    if (!present) {
        trace_start(data);
        trace_address(data, target->dynamic_addr, false, false);
        trace_stop(data);
        result = -EIO;
        goto out;
    }

    for (uint8_t i = 0; i < message_count; i++) {
        struct i3c_msg *message = &messages[i];
        bool read = (message->flags & I3C_MSG_READ) != 0;
        message->num_xfer = 0;
        message->err = I3C_ERROR_CE_NONE;
        if ((message->flags & I3C_MSG_HDR) != 0) {
            result = -ENOTSUP;
            break;
        }
        if (i != 0 || broadcast) {
            trace_start(data);
        }
        trace_address(data, target->dynamic_addr, read, true);
        if (read) {
            lps28dfw_read(&data->sensor, message->buf, message->len);
        } else {
            lps28dfw_write(&data->sensor, message->buf, message->len);
        }
        trace_data(data, message->buf, message->len, read);
        message->num_xfer = message->len;
    }
    trace_stop(data);

out:
    k_mutex_unlock(&data->lock);
    return result;
}

static int i3c_emul_i2c_transfer(const struct device *dev, struct i2c_msg *messages,
    uint8_t message_count, uint16_t address) {
    struct i3c_emul_data *data = dev->data;
    bool present = find_target(dev, address) != NULL;

    if (message_count == 0) {
        return 0;
    }
    k_mutex_lock(&data->lock, K_FOREVER);
    for (uint8_t i = 0; i < message_count; i++) {
        struct i2c_msg *message = &messages[i];
        bool read = (message->flags & I2C_MSG_READ) != 0;
        trace_start(data);
        trace_address(data, address, read, present);
        if (!present) {
            trace_stop(data);
            k_mutex_unlock(&data->lock);
            return -EIO;
        }
        if (read) {
            lps28dfw_read(&data->sensor, message->buf, message->len);
        } else {
            lps28dfw_write(&data->sensor, message->buf, message->len);
        }
        trace_data(data, message->buf, message->len, read);
    }
    trace_stop(data);
    k_mutex_unlock(&data->lock);
    return 0;
}

static int i3c_emul_i2c_configure(const struct device *dev, uint32_t dev_config) {
    struct i3c_emul_data *data = dev->data;
    uint32_t frequency;

    switch (I2C_SPEED_GET(dev_config)) {
        case I2C_SPEED_STANDARD:
            frequency = 100000;
            break;
        case I2C_SPEED_FAST:
            frequency = 400000;
            break;
        case I2C_SPEED_FAST_PLUS:
            frequency = 1000000;
            break;
        default:
            return -EINVAL;
    }
    data->common.ctrl_config.scl.i2c = frequency;
    return 0;
}

static int i3c_emul_i2c_get_config(const struct device *dev, uint32_t *dev_config) {
    struct i3c_emul_data *data = dev->data;
    uint32_t speed;

    switch (data->common.ctrl_config.scl.i2c) {
        case 100000:
            speed = I2C_SPEED_STANDARD;
            break;
        case 400000:
            speed = I2C_SPEED_FAST;
            break;
        case 1000000:
            speed = I2C_SPEED_FAST_PLUS;
            break;
        default:
            return -EINVAL;
    }
    *dev_config = I2C_MODE_CONTROLLER | I2C_SPEED_SET(speed);
    return 0;
}

static int i3c_emul_configure(const struct device *dev, enum i3c_config_type type, void *config) {
    struct i3c_emul_data *data = dev->data;
    if (type != I3C_CONFIG_CONTROLLER) {
        return -ENOTSUP;
    }
    memcpy(&data->common.ctrl_config, config, sizeof(data->common.ctrl_config));
    return 0;
}

static int i3c_emul_config_get(const struct device *dev, enum i3c_config_type type, void *config) {
    struct i3c_emul_data *data = dev->data;
    if (type != I3C_CONFIG_CONTROLLER) {
        return -ENOTSUP;
    }
    memcpy(config, &data->common.ctrl_config, sizeof(data->common.ctrl_config));
    return 0;
}

static int i3c_emul_recover_bus(const struct device *dev) {
    struct i3c_emul_data *data = dev->data;
    k_mutex_lock(&data->lock, K_FOREVER);
    trace_init(data);
    trace_set_line(data, true, false);
    for (int i = 0; i < 9; i++) {
        trace_bit(data, true);
    }
    trace_stop(data);
    k_mutex_unlock(&data->lock);
    return 0;
}

static int i3c_emul_do_daa(const struct device *dev) {
    const struct i3c_emul_config *config = dev->config;
    struct i3c_emul_data *data = dev->data;
    int result = 0;

    k_mutex_lock(&data->lock, K_FOREVER);
    trace_start(data);
    trace_address(data, I3C_BROADCAST_ADDR, false, true);
    trace_byte(data, I3C_CCC_ENTDAA, true);

    for (size_t i = 0; i < config->common.dev_list.num_i3c; i++) {
        struct i3c_device_desc *known = &config->common.dev_list.i3c[i];
        struct i3c_device_desc *target;
        uint8_t address;
        if (known->dynamic_addr != 0) {
            continue;
        }
        result = i3c_dev_list_daa_addr_helper(dev, known->pid, true, false, &target, &address);
        if (result != 0) {
            break;
        }

        uint8_t response[8];
        sys_put_be48(target->pid, response);
        response[6] = LPS28DFW_BCR;
        response[7] = LPS28DFW_DCR;
        trace_start(data);
        trace_address(data, I3C_BROADCAST_ADDR, true, true);
        trace_data(data, response, sizeof(response), true);
        trace_start(data);
        trace_address(data, I3C_BROADCAST_ADDR, false, true);
        trace_byte(data, address << 1, true);

        target->bcr = LPS28DFW_BCR;
        target->dcr = LPS28DFW_DCR;
        target->data_length.mrl = LPS28DFW_MAX_READ_LENGTH;
        target->data_length.mwl = LPS28DFW_MAX_WRITE_LENGTH;
        target->dynamic_addr = address;
        result = i3c_attach_i3c_device(target);
        if (result != 0) {
            target->dynamic_addr = 0;
            break;
        }
    }
    trace_stop(data);
    k_mutex_unlock(&data->lock);
    return result;
}

static int copy_ccc_response(struct i3c_ccc_target_payload *payload,
    const uint8_t *response, size_t response_length) {
    size_t copied = MIN(payload->data_len, response_length);
    if (copied != 0) {
        memcpy(payload->data, response, copied);
    }
    payload->num_xfer = copied;
    return 0;
}

static int direct_ccc(struct i3c_device_desc *target, uint8_t command,
    struct i3c_ccc_target_payload *payload) {
    uint8_t response[6] = {0};
    size_t response_length;

    payload->num_xfer = 0;
    payload->err = I3C_ERROR_CE_NONE;
    if (payload->rnw) {
        switch (command) {
            case I3C_CCC_GETPID:
                sys_put_be48(target->pid, response);
                response_length = sizeof(response);
                break;
            case I3C_CCC_GETBCR:
                response[0] = LPS28DFW_BCR;
                response_length = 1;
                break;
            case I3C_CCC_GETDCR:
                response[0] = LPS28DFW_DCR;
                response_length = 1;
                break;
            case I3C_CCC_GETMRL:
                sys_put_be16(LPS28DFW_MAX_READ_LENGTH, response);
                response_length = 2;
                break;
            case I3C_CCC_GETMWL:
                sys_put_be16(LPS28DFW_MAX_WRITE_LENGTH, response);
                response_length = 2;
                break;
            case I3C_CCC_GETCAPS:
                // Four zero bytes advertise no optional capabilities.
                response_length = 4;
                break;
            case I3C_CCC_GETSTATUS:
            case I3C_CCC_GETMXDS:
                response_length = 2;
                break;
            default:
                return -ENOTSUP;
        }
        return copy_ccc_response(payload, response, response_length);
    }

    switch (command) {
        case I3C_CCC_SETDASA:
        case I3C_CCC_SETNEWDA:
        case I3C_CCC_SETMRL(false):
        case I3C_CCC_SETMWL(false):
        case I3C_CCC_ENEC(false):
        case I3C_CCC_DISEC(false):
            payload->num_xfer = payload->data_len;
            return 0;
        default:
            return -ENOTSUP;
    }
}

static int i3c_emul_do_ccc(const struct device *dev, struct i3c_ccc_payload *payload) {
    struct i3c_emul_data *data = dev->data;
    int result = 0;

    k_mutex_lock(&data->lock, K_FOREVER);
    trace_start(data);
    trace_address(data, I3C_BROADCAST_ADDR, false, true);
    trace_byte(data, payload->ccc.id, true);
    trace_data(data, payload->ccc.data, payload->ccc.data_len, false);
    payload->ccc.num_xfer = payload->ccc.data_len;
    payload->ccc.err = I3C_ERROR_CE_NONE;

    if (i3c_ccc_is_payload_broadcast(payload)) {
        switch (payload->ccc.id) {
            case I3C_CCC_RSTDAA:
            case I3C_CCC_SETAASA:
            case I3C_CCC_RSTACT(true):
            case I3C_CCC_ENEC(true):
            case I3C_CCC_DISEC(true):
            case I3C_CCC_SETMRL(true):
            case I3C_CCC_SETMWL(true):
                break;
            default:
                result = -ENOTSUP;
                break;
        }
    } else {
        for (size_t i = 0; i < payload->targets.num_targets; i++) {
            struct i3c_ccc_target_payload *target_payload = &payload->targets.payloads[i];
            struct i3c_device_desc *target = find_target(dev, target_payload->addr);
            trace_start(data);
            trace_address(data, target_payload->addr, target_payload->rnw, target != NULL);
            if (target == NULL) {
                result = -EIO;
                break;
            }
            result = direct_ccc(target, payload->ccc.id, target_payload);
            if (result == 0) {
                size_t traced = target_payload->rnw ? target_payload->num_xfer : target_payload->data_len;
                trace_data(data, target_payload->data, traced, target_payload->rnw);
            }
            if (result != 0) {
                break;
            }
        }
    }
    trace_stop(data);
    k_mutex_unlock(&data->lock);
    return result;
}

static struct i3c_device_desc *i3c_emul_device_find(const struct device *dev,
    const struct i3c_device_id *id) {
    const struct i3c_emul_config *config = dev->config;
    return i3c_dev_list_find(&config->common.dev_list, id);
}

static DEVICE_API(i3c, i3c_emul_api) = {
    .i2c_api = {
        .configure = i3c_emul_i2c_configure,
        .get_config = i3c_emul_i2c_get_config,
        .transfer = i3c_emul_i2c_transfer,
    },
    .configure = i3c_emul_configure,
    .config_get = i3c_emul_config_get,
    .recover_bus = i3c_emul_recover_bus,
    .do_daa = i3c_emul_do_daa,
    .do_ccc = i3c_emul_do_ccc,
    .i3c_xfers = i3c_emul_i3c_transfer,
    .i3c_device_find = i3c_emul_device_find,
};

static int i3c_emul_init(const struct device *dev) {
    const struct i3c_emul_config *config = dev->config;
    struct i3c_emul_data *data = dev->data;

    k_mutex_init(&data->lock);
    data->scl = true;
    data->sda = true;
    lps28dfw_reset(&data->sensor);
    trace_init(data);

    int result = i3c_addr_slots_init(dev);
    if (result != 0) {
        return result;
    }
    if (config->common.dev_list.num_i3c > 0 &&
        (config->common.flags & I3C_CONTROLLER_FLAG_DISABLE_BUS_INIT) == 0) {
        return i3c_bus_init(dev, &config->common.dev_list);
    }
    return 0;
}

// The descriptor generated by I3C_DEVICE_DESC_DT refers to the child device.
// Instantiate it even though the emulated target has no Zephyr sensor driver.
#define I3C_EMUL_TARGET_DEVICE_DEFINE(node_id)                                      \
    DEVICE_DT_DEFINE(node_id, NULL, NULL, NULL, NULL, POST_KERNEL,                 \
    CONFIG_I3C_CONTROLLER_INIT_PRIORITY, NULL)

#define I3C_EMUL_DEFINE(n)                                                          \
    BUILD_ASSERT(DT_INST_CHILD_NUM_STATUS_OKAY(n) <= 1,                            \
    "one emulated LPS28DFW per controller");                                   \
    DT_FOREACH_CHILD_STATUS_OKAY(DT_DRV_INST(n), I3C_EMUL_TARGET_DEVICE_DEFINE)    \
    static struct i3c_device_desc i3c_emul_targets_##n[] =                         \
        I3C_DEVICE_ARRAY_DT_INST(n);                                               \
    static struct i3c_i2c_device_desc i3c_emul_i2c_targets_##n[] =                 \
        I3C_I2C_DEVICE_ARRAY_DT_INST(n);                                           \
    static struct i3c_emul_data i3c_emul_data_##n = {                              \
        .common.ctrl_config.scl.i3c = DT_INST_PROP_OR(n, i3c_scl_hz, 12500000),     \
        .common.ctrl_config.scl.i2c = DT_INST_PROP_OR(n, i2c_scl_hz, 400000),       \
        .common.ctrl_config.scl_od_min.high_ns = DT_INST_PROP(n, od_thigh_min_ns),  \
        .common.ctrl_config.scl_od_min.low_ns = DT_INST_PROP(n, od_tlow_min_ns),    \
        .common.ctrl_config.scl_pp_min.high_ns = DT_INST_PROP(n, pp_thigh_min_ns),  \
        .common.ctrl_config.tcas_ps = DT_INST_PROP(n, tcas_ps),                     \
    };                                                                             \
    static const struct i3c_emul_config i3c_emul_config_##n = {                    \
        .common.dev_list.i3c = i3c_emul_targets_##n,                               \
        .common.dev_list.num_i3c = ARRAY_SIZE(i3c_emul_targets_##n),               \
        .common.dev_list.i2c = i3c_emul_i2c_targets_##n,                           \
        .common.dev_list.num_i2c = ARRAY_SIZE(i3c_emul_i2c_targets_##n),           \
        .common.flags = I3C_CONTROLLER_CONFIG_FLAGS_DT_INST(n),                    \
    };                                                                             \
    DEVICE_DT_INST_DEFINE(n, i3c_emul_init, NULL, &i3c_emul_data_##n,               \
    &i3c_emul_config_##n, POST_KERNEL, CONFIG_I3C_CONTROLLER_INIT_PRIORITY,     \
    &i3c_emul_api)

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(DT_DRV_COMPAT) <= 1,
    "the fixed Perfetto track names support one emulated I3C bus");
DT_INST_FOREACH_STATUS_OKAY(I3C_EMUL_DEFINE)
