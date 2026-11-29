/*
 * The board's two hooks in ESP-IDF's bootloader (ADR-007, gates 4 and 6).
 *
 * Before its own start, the motors' pins taken: each driver's EN high (off), its STEP and DIR low. On the S3 these pins
 * float from power-on until a program takes them (ADR-007, gate 1), where the RP chips' pull-downs hold STEP low; the
 * bootloader's first hook is the earliest code of ours. The ROM's own time before it is the board's to hold: the
 * driver modules' pull-ups keep EN high through it. The firmware's motors take the same pins later (motors.c, the step
 * pulses), from these levels.
 *
 * After its start, its watchdog set to restart the system and keep RTC memory. The bootloader starts its RTC watchdog
 * to reset the RTC domain too, which clears RTC memory; it runs on into the app as an update's trial's watchdog
 * (sdkconfig: CONFIG_BOOTLOADER_WDT_DISABLE_IN_USER_CODE), and the trial's note lies in RTC memory
 * (src/platform/esp32s3/update_slots_esp32s3.c). So a trial that hangs and is ended by it is told from a power cut, as
 * the RP2040's watchdog keeps its scratch registers.
 */
#include <stdint.h>

#include "esp_log.h"
#include "esp_rom_gpio.h"
#include "hal/wdt_hal.h"
#include "sdkconfig.h"
#include "soc/gpio_reg.h"
#include "soc/gpio_sig_map.h"
#include "soc/rtc.h"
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
#ifdef CONFIG_BOOTLOADER_WDT_ENABLE
    // Its own time, the restart now the system's alone
    wdt_hal_context_t rtc = RWDT_HAL_CONTEXT_DEFAULT();
    uint32_t ticks = (uint32_t) ((uint64_t) CONFIG_BOOTLOADER_WDT_TIME_MS * rtc_clk_slow_freq_get_hz() / 1000);
    wdt_hal_write_protect_disable(&rtc);
    wdt_hal_config_stage(&rtc, WDT_STAGE0, ticks, WDT_STAGE_ACTION_RESET_SYSTEM);
    wdt_hal_feed(&rtc);
    wdt_hal_write_protect_enable(&rtc);
#endif
    ESP_LOGI("ot", "Motor pins: the drivers' EN high, STEP and DIR low, since the bootloader's first hook");
}
