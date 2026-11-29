/*
 * An SPI bus on the ESP32-S3, written only (chip_spi.h; ADR-007, gate 3), by ESP-IDF's SPI master driver: SPI2 or SPI3
 * by the pin map's number, a device on it with no chip select of the driver's (the display's driver sets its own
 * between writes). No DMA: a write is sent in pieces of the bus's own buffer, 64 bytes, each waited for, so the call
 * returns once its last bit is out, and its bytes may lie anywhere, in flash too.
 */
#include "chip_spi.h"

#include <stdio.h>

#include "driver/spi_master.h"
#include "soc/soc_caps.h"

#define CHIP_SPI_PIECE SOC_SPI_MAXIMUM_BUFFER_SIZE

static spi_device_handle_t chip_spi_devices[SOC_SPI_PERIPH_NUM];


void chip_spi_open(unsigned int bus, unsigned int sck_pin, unsigned int tx_pin, uint32_t rate_hz) {
    if (bus != SPI2_HOST && bus != SPI3_HOST) {
        printf("ESP32-S3: no SPI%u to open\n", bus);
        return;
    }
    spi_bus_config_t config = {
        .mosi_io_num = (int) tx_pin,
        .miso_io_num = -1,
        .sclk_io_num = (int) sck_pin,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = CHIP_SPI_PIECE,
    };
    spi_device_interface_config_t device = {
        .mode = 0,
        .clock_speed_hz = (int) rate_hz,
        .spics_io_num = -1,
        .queue_size = 1,
    };
    if (spi_bus_initialize((spi_host_device_t) bus, &config, SPI_DMA_DISABLED) != ESP_OK ||
        spi_bus_add_device((spi_host_device_t) bus, &device, &chip_spi_devices[bus]) != ESP_OK) {
        chip_spi_devices[bus] = NULL;
        printf("ESP32-S3: SPI%u did not open\n", bus);
    }
}


void chip_spi_write(unsigned int bus, const uint8_t *data, size_t len) {
    if (bus >= SOC_SPI_PERIPH_NUM || chip_spi_devices[bus] == NULL) {
        return;
    }
    for (size_t at = 0; at < len; at += CHIP_SPI_PIECE) {
        spi_transaction_t piece = {
            .length = 8 * (len - at < CHIP_SPI_PIECE ? len - at : CHIP_SPI_PIECE),
            .tx_buffer = data + at,
        };
        spi_device_polling_transmit(chip_spi_devices[bus], &piece);
    }
}
