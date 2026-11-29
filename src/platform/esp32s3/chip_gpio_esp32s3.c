/*
 * The pins on the ESP32-S3 (chip_gpio.h; ADR-007, gate 3), by ESP-IDF's GPIO driver. An output keeps its input on, so
 * a read of it gives its level, as on the RP chips. The edges go through ESP-IDF's per-pin interrupt service, each
 * pin's call given its number.
 */
#include "chip_gpio.h"

#include <stdint.h>

#include "driver/gpio.h"


void chip_gpio_output(unsigned int pin, bool level) {
    gpio_set_level((gpio_num_t) pin, level);     // the level first, so the pin never shows another
    gpio_config_t config = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&config);
}


void chip_gpio_put(unsigned int pin, bool level) {
    gpio_set_level((gpio_num_t) pin, level);
}


void chip_gpio_input(unsigned int pin, bool pull_up) {
    gpio_config_t config = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = pull_up ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&config);
}


bool chip_gpio_get(unsigned int pin) {
    return gpio_get_level((gpio_num_t) pin) != 0;
}


static chip_gpio_edge_fn chip_gpio_edge_calls[GPIO_NUM_MAX];
static bool chip_gpio_service;      // ESP-IDF's per-pin service, installed once for every pin

static void chip_gpio_irq(void *arg) {
    unsigned int pin = (unsigned int) (uintptr_t) arg;
    chip_gpio_edge_calls[pin](pin);
}


bool chip_gpio_on_edges(unsigned int pin, unsigned int edges, chip_gpio_edge_fn on_edge) {
    if (pin >= GPIO_NUM_MAX || !GPIO_IS_VALID_GPIO(pin) || on_edge == NULL || edges == 0) {
        return false;
    }
    if (!chip_gpio_service) {
        if (gpio_install_isr_service(0) != ESP_OK) {
            return false;
        }
        chip_gpio_service = true;
    }
    gpio_int_type_t type = edges == CHIP_GPIO_EDGE_BOTH   ? GPIO_INTR_ANYEDGE
                           : edges == CHIP_GPIO_EDGE_FALL ? GPIO_INTR_NEGEDGE
                                                          : GPIO_INTR_POSEDGE;
    chip_gpio_edge_calls[pin] = on_edge;
    return gpio_set_intr_type((gpio_num_t) pin, type) == ESP_OK &&
           gpio_isr_handler_add((gpio_num_t) pin, chip_gpio_irq, (void *) (uintptr_t) pin) == ESP_OK &&
           gpio_intr_enable((gpio_num_t) pin) == ESP_OK;
}
