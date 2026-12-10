// This file is part of the CircuitPython project: https://circuitpython.org
//
// SPDX-FileCopyrightText: Copyright (c) 2026 Adafruit Industries LLC
//
// SPDX-License-Identifier: MIT

#include "shared-bindings/async_i3c/Controller.h"

#include <string.h>

#include "esp_heap_caps.h"
#include "py/runtime.h"
#include "shared-bindings/microcontroller/Pin.h"
#include "supervisor/port.h"

#define I3C_DMA_ALIGNMENT 64
#define I3C_MAX_DMA_TRANSFER 65535
#define I3C_MAX_TARGETS 16
#define I3C_QUEUE_DEPTH 4

static mp_negative_errno_t convert_error(esp_err_t result) {
    switch (result) {
        case ESP_OK:
            return 0;
        case ESP_ERR_NO_MEM:
            return -MP_ENOMEM;
        case ESP_ERR_INVALID_ARG:
        case ESP_ERR_INVALID_SIZE:
            return -MP_EINVAL;
        case ESP_ERR_TIMEOUT:
            return -MP_ETIMEDOUT;
        case ESP_ERR_NOT_SUPPORTED:
            return -MP_EOPNOTSUPP;
        case ESP_ERR_NOT_FOUND:
        case ESP_ERR_INVALID_STATE:
            return -MP_ENODEV;
        default:
            return -MP_EIO;
    }
}

static void synchronous_result(async_i3c_i3c_obj_t *self, esp_err_t result,
    circuitpy_async_flag_t *done) {
    self->result = convert_error(result);
    CIRCUITPY_ASYNC_FLAG_SET(done);
}

static void start_operation(async_i3c_i3c_obj_t *self, circuitpy_async_flag_t *done) {
    CIRCUITPY_ASYNC_FLAG_INIT(done);
    self->done = done;
    self->result = 0;
    self->present = false;
    self->async_active = false;
    self->i3c_target = NULL;
    self->i2c_target = NULL;
    self->tx_bounce = NULL;
    self->rx_bounce = NULL;
    self->read_destination = NULL;
    self->read_length = 0;
    self->received_length = 0;
}

static bool i3c_transfer_done(i3c_master_i3c_device_handle_t dev,
    const i3c_master_i3c_device_event_data_t *event, void *arg) {
    (void)dev;
    async_i3c_i3c_obj_t *self = arg;
    self->result = event->event == I3C_MASTER_EVENT_NACK ? -MP_ENODEV : 0;
    self->received_length = event->data_size;
    CIRCUITPY_ASYNC_FLAG_SET(self->done);
    port_wake_main_task_from_isr();
    return false;
}

static bool i2c_transfer_done(i3c_master_i2c_device_handle_t dev,
    const i3c_master_i2c_device_event_data_t *event, void *arg) {
    (void)dev;
    async_i3c_i3c_obj_t *self = arg;
    self->result = event->event == I3C_MASTER_EVENT_NACK ? -MP_ENODEV : 0;
    self->received_length = event->data_size;
    CIRCUITPY_ASYNC_FLAG_SET(self->done);
    port_wake_main_task_from_isr();
    return false;
}

void common_hal_async_i3c_i3c_construct(async_i3c_i3c_obj_t *self, const mcu_pin_obj_t *scl,
    const mcu_pin_obj_t *sda, uint32_t frequency, uint32_t i2c_frequency, uint32_t timeout_ms) {
    assert_pin_free(scl);
    assert_pin_free(sda);
    mp_obj_base_t base = self->base;
    memset(self, 0, sizeof(*self));
    self->base = base;
    circuitpy_async_lock_init(&self->lock);
    self->frequency = frequency;
    self->i2c_frequency = i2c_frequency;
    self->timeout_ms = timeout_ms;

    i3c_master_bus_config_t config = {
        .sda_io_num = sda->number,
        .scl_io_num = scl->number,
        .clock_source = I3C_MASTER_CLK_SRC_DEFAULT,
        .trans_queue_depth = I3C_QUEUE_DEPTH,
        .intr_priority = 0,
        .i3c_scl_freq_hz_od = MIN(frequency, 1000000),
        .i3c_scl_freq_hz_pp = frequency,
        .i3c_scl_pp_duty_cycle = 0,
        .i3c_scl_od_duty_cycle = 0,
        .i3c_sda_od_hold_time_ns = 25,
        .i3c_sda_pp_hold_time_ns = 0,
        .entdaa_device_num = I3C_MAX_TARGETS,
        .internal_pullup_resistor_val = I3C_MASTER_INTERNAL_PULLUP_RESISTOR_DISABLED,
        .flags = {
            .enable_async_trans = true,
            .ibi_rstart_trans_en = true,
        },
    };
    esp_err_t result = i3c_new_master_bus(&config, &self->handle);
    if (result != ESP_OK) {
        self->handle = NULL;
        mp_raise_OSError(-convert_error(result));
    }

    i3c_master_dma_config_t dma_config = {
        .max_transfer_size = I3C_MAX_DMA_TRANSFER,
        .dma_burst_size = 16,
    };
    result = i3c_master_bus_decorate_dma(self->handle, &dma_config);
    if (result != ESP_OK) {
        (void)i3c_del_master_bus(self->handle);
        self->handle = NULL;
        mp_raise_OSError(-convert_error(result));
    }

    self->scl = scl;
    self->sda = sda;
    claim_pin(scl);
    claim_pin(sda);
}

bool common_hal_async_i3c_i3c_deinited(async_i3c_i3c_obj_t *self) {
    return self->handle == NULL;
}

static void free_bounce_buffers(async_i3c_i3c_obj_t *self) {
    if (self->tx_bounce != NULL) {
        heap_caps_free(self->tx_bounce);
        self->tx_bounce = NULL;
    }
    if (self->rx_bounce != NULL) {
        heap_caps_free(self->rx_bounce);
        self->rx_bounce = NULL;
    }
}

mp_negative_errno_t common_hal_async_i3c_i3c_finish(async_i3c_i3c_obj_t *self,
    circuitpy_async_flag_t *done) {
    if (self->done != done) {
        return 0;
    }
    if (self->async_active) {
        // Once the completion callback has run this only returns the descriptor to the driver's
        // ready queue. A zero timeout keeps completion and cancellation non-blocking here.
        esp_err_t result = i3c_master_bus_wait_all_done(self->handle, 0);
        if (result != ESP_OK && self->result == 0) {
            self->result = convert_error(result);
        }
        self->async_active = false;
    }
    if (self->rx_bounce != NULL && self->read_destination != NULL) {
        size_t len = MIN(self->read_length, self->received_length);
        memcpy(self->read_destination, self->rx_bounce, len);
    }
    free_bounce_buffers(self);
    if (self->i2c_target != NULL) {
        esp_err_t result = i3c_master_bus_rm_i2c_device(self->i2c_target);
        if (result != ESP_OK && self->result == 0) {
            self->result = convert_error(result);
        }
        self->i2c_target = NULL;
    }
    self->i3c_target = NULL;
    self->read_destination = NULL;
    self->done = NULL;
    return self->result;
}

static void wait_done(async_i3c_i3c_obj_t *self) {
    if (self->done == NULL) {
        return;
    }
    if (self->async_active) {
        // The IDF API has no cancellation operation. Waiting for the queued transaction also
        // guarantees that its bounce buffers and temporary device handle remain valid.
        (void)i3c_master_bus_wait_all_done(self->handle, -1);
        CIRCUITPY_ASYNC_FLAG_SET(self->done);
    }
    (void)common_hal_async_i3c_i3c_finish(self, self->done);
}

void common_hal_async_i3c_i3c_deinit(async_i3c_i3c_obj_t *self) {
    if (common_hal_async_i3c_i3c_deinited(self)) {
        return;
    }
    circuitpy_async_lock_deinit(&self->lock);
    wait_done(self);

    if (self->targets != NULL) {
        size_t count = 0;
        if (i3c_master_get_device_count(self->targets, &count) == ESP_OK) {
            for (size_t i = 0; i < count; i++) {
                i3c_master_i3c_device_handle_t target;
                if (i3c_master_get_device_handle(self->targets, i, &target) == ESP_OK) {
                    (void)i3c_master_bus_rm_i3c_device(target);
                }
            }
        }
        (void)i3c_master_free_device_handle_table(self->targets);
        self->targets = NULL;
    }
    (void)i3c_del_master_bus(self->handle);
    self->handle = NULL;
    common_hal_reset_pin(self->scl);
    common_hal_reset_pin(self->sda);
    self->scl = NULL;
    self->sda = NULL;
}

void common_hal_async_i3c_i3c_mark_deinit(async_i3c_i3c_obj_t *self) {
    self->handle = NULL;
}

uint32_t common_hal_async_i3c_i3c_get_frequency(async_i3c_i3c_obj_t *self) {
    return self->frequency;
}

uint32_t common_hal_async_i3c_i3c_get_i2c_frequency(async_i3c_i3c_obj_t *self) {
    return self->i2c_frequency;
}

circuitpy_async_lock_obj_t *common_hal_async_i3c_i3c_get_lock(async_i3c_i3c_obj_t *self) {
    return &self->lock;
}

static esp_err_t prepare_i2c_target(async_i3c_i3c_obj_t *self, uint8_t address) {
    i3c_device_i2c_config_t config = {
        .device_address = address,
        .scl_freq_hz = self->i2c_frequency,
    };
    esp_err_t result = i3c_master_bus_add_i2c_device(self->handle, &config, &self->i2c_target);
    if (result != ESP_OK) {
        return result;
    }
    i3c_master_i2c_event_callbacks_t callbacks = {
        .on_trans_done = i2c_transfer_done,
    };
    return i3c_master_i2c_device_register_event_callbacks(self->i2c_target, &callbacks, self);
}

static esp_err_t prepare_i3c_target(async_i3c_i3c_obj_t *self, uint8_t address) {
    if (self->targets == NULL) {
        return ESP_ERR_NOT_FOUND;
    }
    size_t count = 0;
    esp_err_t result = i3c_master_get_device_count(self->targets, &count);
    if (result != ESP_OK) {
        return result;
    }
    for (size_t i = 0; i < count; i++) {
        i3c_master_i3c_device_handle_t target;
        result = i3c_master_get_device_handle(self->targets, i, &target);
        if (result != ESP_OK) {
            return result;
        }
        i3c_device_information_t info;
        result = i3c_master_i3c_device_get_info(target, &info);
        if (result != ESP_OK) {
            return result;
        }
        if (info.dynamic_addr == address) {
            self->i3c_target = target;
            i3c_master_i3c_event_callbacks_t callbacks = {
                .on_trans_done = i3c_transfer_done,
            };
            return i3c_master_i3c_device_register_event_callbacks(target, &callbacks, self);
        }
    }
    return ESP_ERR_NOT_FOUND;
}

static uint8_t *allocate_bounce(size_t len) {
    if (len == 0) {
        return NULL;
    }
    return heap_caps_aligned_alloc(I3C_DMA_ALIGNMENT, len,
        MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
}

static void start_transfer(async_i3c_i3c_obj_t *self, uint8_t address,
    const uint8_t *out_data, size_t out_len, uint8_t *in_data, size_t in_len, bool i2c,
    circuitpy_async_flag_t *done) {
    start_operation(self, done);
    if (out_len > I3C_MAX_DMA_TRANSFER || in_len > I3C_MAX_DMA_TRANSFER) {
        synchronous_result(self, ESP_ERR_INVALID_SIZE, done);
        return;
    }
    esp_err_t result = i2c ? prepare_i2c_target(self, address) : prepare_i3c_target(self, address);
    if (result != ESP_OK) {
        synchronous_result(self, result, done);
        return;
    }

    if (out_len != 0) {
        self->tx_bounce = allocate_bounce(out_len);
        if (self->tx_bounce == NULL) {
            synchronous_result(self, ESP_ERR_NO_MEM, done);
            return;
        }
        memcpy(self->tx_bounce, out_data, out_len);
    }
    if (in_len != 0) {
        self->rx_bounce = allocate_bounce(in_len);
        if (self->rx_bounce == NULL) {
            synchronous_result(self, ESP_ERR_NO_MEM, done);
            return;
        }
        self->read_destination = in_data;
        self->read_length = in_len;
    }

    int timeout = self->timeout_ms > INT_MAX ? INT_MAX : (int)self->timeout_ms;
    if (i2c) {
        if (in_len == 0) {
            result = i3c_master_i2c_device_transmit(self->i2c_target, self->tx_bounce, out_len, timeout);
        } else if (out_len == 0) {
            result = i3c_master_i2c_device_receive(self->i2c_target, self->rx_bounce, in_len, timeout);
        } else {
            result = i3c_master_i2c_device_transmit_receive(self->i2c_target, self->tx_bounce,
                out_len, self->rx_bounce, in_len, timeout);
        }
    } else {
        if (in_len == 0) {
            result = i3c_master_i3c_device_transmit(self->i3c_target, self->tx_bounce, out_len, timeout);
        } else if (out_len == 0) {
            result = i3c_master_i3c_device_receive(self->i3c_target, self->rx_bounce, in_len, timeout);
        } else {
            result = i3c_master_i3c_device_transmit_receive(self->i3c_target, self->tx_bounce,
                out_len, self->rx_bounce, in_len, timeout);
        }
    }
    if (result != ESP_OK) {
        synchronous_result(self, result, done);
        return;
    }
    self->async_active = true;

    if (in_len == 0) {
        // ESP-IDF currently invokes on_trans_done only for transactions with a read buffer.
        // Reap write-only transactions here instead of leaving their completion unobservable.
        // Reads and write-then-read transactions complete asynchronously through the callback.
        result = i3c_master_bus_wait_all_done(self->handle, timeout);
        if (result != ESP_OK) {
            // A timeout does not cancel DMA. Drain it before finish() frees the bounce buffer.
            (void)i3c_master_bus_wait_all_done(self->handle, -1);
        }
        self->present = result == ESP_OK;
        synchronous_result(self, result, done);
    }
}

void *common_hal_async_i3c_i3c_write_start(async_i3c_i3c_obj_t *self, uint8_t address,
    const uint8_t *data, size_t len, bool i2c, circuitpy_async_flag_t *done) {
    if (!i2c && len == 0) {
        start_operation(self, done);
        CIRCUITPY_ASYNC_FLAG_SET(done);
        return NULL;
    }
    start_transfer(self, address, data, len, NULL, 0, i2c, done);
    return NULL;
}

void *common_hal_async_i3c_i3c_read_start(async_i3c_i3c_obj_t *self, uint8_t address,
    uint8_t *data, size_t len, bool i2c, circuitpy_async_flag_t *done) {
    start_transfer(self, address, NULL, 0, data, len, i2c, done);
    return NULL;
}

void *common_hal_async_i3c_i3c_write_read_start(async_i3c_i3c_obj_t *self, uint8_t address,
    const uint8_t *out_data, size_t out_len, uint8_t *in_data, size_t in_len, bool i2c,
    circuitpy_async_flag_t *done) {
    start_transfer(self, address, out_data, out_len, in_data, in_len, i2c, done);
    return NULL;
}

void *common_hal_async_i3c_i3c_probe_start(async_i3c_i3c_obj_t *self, uint8_t address,
    circuitpy_async_flag_t *done) {
    uint8_t dummy = 0;
    start_transfer(self, address, &dummy, 0, NULL, 0, true, done);
    self->present = self->result == 0;
    // Probe reports driver errors as absence, matching busio.I2C.
    self->result = 0;
    CIRCUITPY_ASYNC_FLAG_SET(done);
    return NULL;
}

void *common_hal_async_i3c_i3c_ccc_write_start(async_i3c_i3c_obj_t *self, uint8_t command,
    uint8_t address, const uint8_t *data, size_t len, circuitpy_async_flag_t *done) {
    start_operation(self, done);
    i3c_master_ccc_transfer_config_t transfer = {
        .ccc_command = command,
        .direction = I3C_MASTER_TRANSFER_DIRECTION_WRITE,
        .device_address = address,
        .data = (uint8_t *)data,
        .data_size = len,
    };
    synchronous_result(self, i3c_master_transfer_ccc(self->handle, &transfer), done);
    return NULL;
}

void *common_hal_async_i3c_i3c_ccc_read_start(async_i3c_i3c_obj_t *self, uint8_t command,
    uint8_t address, uint8_t *data, size_t len, circuitpy_async_flag_t *done) {
    start_operation(self, done);
    i3c_master_ccc_transfer_config_t transfer = {
        .ccc_command = command,
        .direction = I3C_MASTER_TRANSFER_DIRECTION_READ,
        .device_address = address,
        .data = data,
        .data_size = len,
    };
    synchronous_result(self, i3c_master_transfer_ccc(self->handle, &transfer), done);
    return NULL;
}

void *common_hal_async_i3c_i3c_assign_dynamic_addresses_start(async_i3c_i3c_obj_t *self,
    circuitpy_async_flag_t *done) {
    start_operation(self, done);
    // Keep the table: its device handles are used by subsequent private transfers.
    esp_err_t result = self->targets != NULL ? ESP_OK :
        i3c_master_scan_devices_by_entdaa(self->handle, &self->targets);
    synchronous_result(self, result, done);
    return NULL;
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
    if (self->targets != NULL) {
        (void)i3c_master_get_device_count(self->targets, &count);
    }
    return count;
}

bool common_hal_async_i3c_i3c_target_info(async_i3c_i3c_obj_t *self, size_t index,
    async_i3c_target_info_t *info) {
    if (self->targets == NULL || index >= common_hal_async_i3c_i3c_target_count(self)) {
        return false;
    }
    i3c_master_i3c_device_handle_t target;
    if (i3c_master_get_device_handle(self->targets, index, &target) != ESP_OK) {
        return false;
    }
    i3c_device_information_t native_info;
    if (i3c_master_i3c_device_get_info(target, &native_info) != ESP_OK) {
        return false;
    }
    info->dynamic_address = native_info.dynamic_addr;
    info->static_address = 0;
    info->pid = native_info.pid;
    info->bcr = native_info.bcr;
    info->dcr = native_info.dcr;
    return true;
}
