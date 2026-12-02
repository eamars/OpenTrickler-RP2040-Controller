/*
 * A serial port on the ESP32-S3 (chip_serial.h; ADR-007, gate 4), by ESP-IDF's UART driver: UART1 and UART2 (UART0 is
 * the module's CH343's, where the ROM prints). The driver's interrupt moves each byte into its buffer as it comes (a
 * threshold of one byte, and the line's idle time the least), so a reader sleeping in uart_read_bytes() wakes at each
 * byte, as the RP chips' reader wakes at its FIFO.
 */
#include "chip_serial.h"

#include <stdbool.h>
#include <stdio.h>

#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define CHIP_SERIAL_RX_BUFFER 512       // the driver's, in bytes: the scale's longest frames many times over

static bool chip_serial_opened[UART_NUM_MAX];


void chip_serial_open(unsigned int port, unsigned int tx_pin, unsigned int rx_pin, uint32_t baud) {
    if (port >= UART_NUM_MAX || chip_serial_opened[port]) {
        return;
    }
    uart_config_t config = {
        .baud_rate = (int) baud,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    if (uart_driver_install((uart_port_t) port, CHIP_SERIAL_RX_BUFFER, 0, 0, NULL, 0) != ESP_OK ||
        uart_param_config((uart_port_t) port, &config) != ESP_OK ||
        uart_set_pin((uart_port_t) port, (int) tx_pin, (int) rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
        printf("ESP32-S3: UART%u did not open on pins %u and %u\n", port, tx_pin, rx_pin);
        return;
    }
    uart_set_rx_full_threshold((uart_port_t) port, 1);
    uart_set_rx_timeout((uart_port_t) port, 1);
    chip_serial_opened[port] = true;
}


void chip_serial_format(unsigned int port, unsigned int data_bits, unsigned int stop_bits, chip_serial_parity_t parity) {
    if (port >= UART_NUM_MAX || !chip_serial_opened[port]) {
        return;
    }
    uart_set_word_length((uart_port_t) port, data_bits == 7 ? UART_DATA_7_BITS : data_bits == 6 ? UART_DATA_6_BITS
                                                                : data_bits == 5 ? UART_DATA_5_BITS : UART_DATA_8_BITS);
    uart_set_stop_bits((uart_port_t) port, stop_bits == 2 ? UART_STOP_BITS_2 : UART_STOP_BITS_1);
    uart_set_parity((uart_port_t) port, parity == CHIP_SERIAL_PARITY_EVEN  ? UART_PARITY_EVEN
                                        : parity == CHIP_SERIAL_PARITY_ODD ? UART_PARITY_ODD
                                                                           : UART_PARITY_DISABLE);
}


void chip_serial_baud(unsigned int port, uint32_t baud) {
    if (port < UART_NUM_MAX && chip_serial_opened[port]) {
        uart_set_baudrate((uart_port_t) port, baud);
    }
}


int chip_serial_read(unsigned int port) {
    uint8_t byte;
    if (port >= UART_NUM_MAX || !chip_serial_opened[port]) {
        return CHIP_SERIAL_NONE;
    }
    return uart_read_bytes((uart_port_t) port, &byte, 1, 0) == 1 ? byte : CHIP_SERIAL_NONE;
}


int chip_serial_read_within(unsigned int port, uint32_t timeout_us) {
    if (port >= UART_NUM_MAX || !chip_serial_opened[port]) {
        return CHIP_SERIAL_NONE;
    }
    uint8_t byte;
    const uint32_t tick_us = 1000000u / configTICK_RATE_HZ;
    // A tick or more: the task sleeps on the driver until a byte comes, for the whole ticks the time holds and one
    // more, as the RP chips' wait does not end before its time
    if (timeout_us >= tick_us && xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
        TickType_t ticks = (TickType_t) (timeout_us / tick_us + 1);
        return uart_read_bytes((uart_port_t) port, &byte, 1, ticks) == 1 ? byte : CHIP_SERIAL_NONE;
    }
    // Shorter: it spins
    int64_t until_us = esp_timer_get_time() + timeout_us;
    do {
        if (uart_read_bytes((uart_port_t) port, &byte, 1, 0) == 1) {
            return byte;
        }
    } while (esp_timer_get_time() < until_us);
    return CHIP_SERIAL_NONE;
}


void chip_serial_write(unsigned int port, const uint8_t *data, size_t len) {
    if (port < UART_NUM_MAX && chip_serial_opened[port]) {
        uart_write_bytes((uart_port_t) port, data, len);
    }
}
