/*
 * The motors' pins taken in the bootloader, before its own start (ADR-007, gate 4): each driver's EN high (off), its
 * STEP and DIR low. On the S3 these pins float from power-on until a program takes them (ADR-007, gate 1), where the
 * RP chips' pull-downs hold STEP low; the bootloader's first hook is the earliest code of ours. The ROM's own time
 * before it is the board's to hold: the driver modules' pull-ups keep EN high through it.
 *
 * The firmware's motors take the same pins later (motors.c, the step pulses), from these levels.
 */
#include <stdint.h>

#include "esp_log.h"
#include "esp_rom_gpio.h"
#include "soc/gpio_reg.h"
#include "soc/gpio_sig_map.h"
#include "soc/soc.h"

#include "esp32s3_pico_config.h"


// Tells the linker to take this file whole: the bootloader's hooks are weak
void bootloader_hooks_include(void) {
}


// A pin made a plain output at `level`: the level first, then the output on, so it shows no other
static void motor_pin_take(uint32_t pin, uint32_t level) {
    uint32_t bit = 1u << (pin % 32);
    if (pin < 32) {
        REG_WRITE(level ? GPIO_OUT_W1TS_REG : GPIO_OUT_W1TC_REG, bit);
    }
    else {
        REG_WRITE(level ? GPIO_OUT1_W1TS_REG : GPIO_OUT1_W1TC_REG, bit);
    }
    esp_rom_gpio_pad_select_gpio(pin);
    esp_rom_gpio_connect_out_signal(pin, SIG_GPIO_OUT_IDX, false, false);
}


// Registers only: nothing of the bootloader is set up yet, its memory not cleared
void bootloader_before_init(void) {
    motor_pin_take(COARSE_MOTOR_EN_PIN, 1);
    motor_pin_take(FINE_MOTOR_EN_PIN, 1);
    motor_pin_take(COARSE_MOTOR_STEP_PIN, 0);
    motor_pin_take(FINE_MOTOR_STEP_PIN, 0);
    motor_pin_take(COARSE_MOTOR_DIR_PIN, 0);
    motor_pin_take(FINE_MOTOR_DIR_PIN, 0);
}


void bootloader_after_init(void) {
    ESP_LOGI("ot", "Motor pins: the drivers' EN high, STEP and DIR low, since the bootloader's first hook");
}
