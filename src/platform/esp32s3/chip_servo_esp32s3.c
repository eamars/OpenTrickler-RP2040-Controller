/*
 * Two servos on the ESP32-S3 (chip_servo.h; ADR-007, gate 4), by ESP-IDF's LEDC: one timer at 50 Hz, a channel on it
 * for each pin, each width at the timer's 14 bits (1.22 us). A width is the interface's share of the period, 65535
 * the whole, given the nearest step.
 *
 * Unlike the RP chips' one register, the two channels' widths are written one after the other, and each takes effect
 * at its channel's next period: when a period starts between the two writes, the second width comes a period (20 ms)
 * after the first (chip_servo.h's rule, the owner's word to change: ADR-007, F8).
 */
#include "chip_servo.h"

#include <stdio.h>

#include "driver/ledc.h"

#define SERVO_HZ 50
#define SERVO_BITS LEDC_TIMER_14_BIT
#define SERVO_WHOLE (1u << 14)

static bool chip_servo_opened;


bool chip_servo_open(unsigned int pin0, unsigned int pin1) {
    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = SERVO_BITS,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = SERVO_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    if (ledc_timer_config(&timer) != ESP_OK) {
        printf("ESP32-S3: the servos' timer did not start\n");
        return false;
    }
    const unsigned int pins[2] = {pin0, pin1};
    for (unsigned int idx = 0; idx < 2; idx += 1) {
        // Each 0 wide until set: the pin low, no pulse
        ledc_channel_config_t channel = {
            .gpio_num = (int) pins[idx],
            .speed_mode = LEDC_LOW_SPEED_MODE,
            .channel = (ledc_channel_t) idx,
            .timer_sel = LEDC_TIMER_0,
            .duty = 0,
            .hpoint = 0,
        };
        if (ledc_channel_config(&channel) != ESP_OK) {
            printf("ESP32-S3: servo %u's channel did not start\n", idx);
            return false;
        }
    }
    chip_servo_opened = true;
    return true;
}


// A width's share of 65535 as the nearest of the timer's steps
static uint32_t chip_servo_duty(uint16_t width) {
    return ((uint32_t) width * SERVO_WHOLE + 65535u / 2) / 65535u;
}


void chip_servo_set(uint16_t width0, uint16_t width1) {
    if (!chip_servo_opened) {
        return;
    }
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, chip_servo_duty(width0));
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, chip_servo_duty(width1));
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
}
