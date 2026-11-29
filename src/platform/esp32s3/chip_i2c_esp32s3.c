/*
 * An I2C bus on the ESP32-S3 (chip_i2c.h; ADR-007, gate 3), by ESP-IDF's I2C master driver. The driver speaks to a
 * device by a handle of its own, made for its address: one is made the first time an address is spoken to and kept.
 * Its calls take a whole transfer's time limit, so each is given its bytes' (the address's among them) times the
 * header's limit for one.
 */
#include "chip_i2c.h"

#include <stdio.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#if RC_TEST_I2C_HELD_LOW
#include "driver/gpio.h"
#include "esp_rom_gpio.h"
#include "soc/gpio_sig_map.h"
#endif

#define CHIP_I2C_BUSES 2
#define CHIP_I2C_DEVICES 4      // the addresses spoken to on a bus: the EEPROM's (its test build's another)

typedef struct {
    i2c_master_bus_handle_t bus;
    uint32_t rate_hz;
    struct {
        uint8_t addr;
        i2c_master_dev_handle_t handle;
    } devices[CHIP_I2C_DEVICES];
} chip_i2c_bus_t;

static chip_i2c_bus_t chip_i2c_buses[CHIP_I2C_BUSES];


void chip_i2c_open(unsigned int bus, unsigned int sda_pin, unsigned int scl_pin, uint32_t rate_hz, bool pull_ups) {
    if (bus >= CHIP_I2C_BUSES || chip_i2c_buses[bus].bus != NULL) {
        return;
    }
    i2c_master_bus_config_t config = {
        .i2c_port = (i2c_port_num_t) bus,
        .sda_io_num = (gpio_num_t) sda_pin,
        .scl_io_num = (gpio_num_t) scl_pin,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = pull_ups,
    };
    if (i2c_new_master_bus(&config, &chip_i2c_buses[bus].bus) != ESP_OK) {
        chip_i2c_buses[bus].bus = NULL;
        printf("ESP32-S3: I2C%u did not open on pins %u and %u\n", bus, sda_pin, scl_pin);
        return;
    }
    chip_i2c_buses[bus].rate_hz = rate_hz;
    // A device that does not answer is the caller's to report (the EEPROM's absence): the driver's own line on a
    // timeout would say it again, on every call
    esp_log_level_set("i2c.master", ESP_LOG_NONE);
#if RC_TEST_I2C_HELD_LOW
    // A test build (ADR-017, gate 1; ADR-007, B4): the data line driven low, as a device stuck mid-byte holds it. The
    // pad's output is taken from the I2C to a plain low, its input left the I2C's, so the bus reads its own line held
    // low, as the RP chips' pad override does: every call must end at its time limit
    gpio_set_level((gpio_num_t) sda_pin, 0);
    esp_rom_gpio_connect_out_signal(sda_pin, SIG_GPIO_OUT_IDX, false, false);
#endif
}


// The driver's handle for a device, made the first time it is spoken to. NULL on a bus not open, or no room
static i2c_master_dev_handle_t chip_i2c_device(unsigned int bus, uint8_t addr) {
    if (bus >= CHIP_I2C_BUSES || chip_i2c_buses[bus].bus == NULL) {
        return NULL;
    }
    chip_i2c_bus_t *open = &chip_i2c_buses[bus];
    for (unsigned int idx = 0; idx < CHIP_I2C_DEVICES; idx += 1) {
        if (open->devices[idx].handle != NULL && open->devices[idx].addr == addr) {
            return open->devices[idx].handle;
        }
        if (open->devices[idx].handle == NULL) {
            i2c_device_config_t config = {
                .dev_addr_length = I2C_ADDR_BIT_LEN_7,
                .device_address = addr,
                .scl_speed_hz = open->rate_hz,
            };
            if (i2c_master_bus_add_device(open->bus, &config, &open->devices[idx].handle) != ESP_OK) {
                open->devices[idx].handle = NULL;
                return NULL;
            }
            open->devices[idx].addr = addr;
            return open->devices[idx].handle;
        }
    }
    return NULL;
}


// A transfer's limit in ms: each byte's, the address's among them, at least 1 ms
static int chip_i2c_limit_ms(size_t bytes) {
    uint64_t us = (uint64_t) (bytes + 1) * CHIP_I2C_BYTE_LIMIT_US;
    return (int) (us / 1000u > 0 ? us / 1000u : 1);
}


bool chip_i2c_write(unsigned int bus, uint8_t addr, const uint8_t *data, size_t len) {
    i2c_master_dev_handle_t device = chip_i2c_device(bus, addr);
    return device != NULL && i2c_master_transmit(device, data, len, chip_i2c_limit_ms(len)) == ESP_OK;
}


bool chip_i2c_write_read(unsigned int bus, uint8_t addr, const uint8_t *out, size_t out_len, uint8_t *in,
                         size_t in_len) {
    i2c_master_dev_handle_t device = chip_i2c_device(bus, addr);
    return device != NULL &&
           i2c_master_transmit_receive(device, out, out_len, in, in_len, chip_i2c_limit_ms(out_len + in_len + 1)) ==
               ESP_OK;
}
