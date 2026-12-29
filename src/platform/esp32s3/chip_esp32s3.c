/*
 * The system on the ESP32-S3 (chip.h; ADR-007, gate 2): ESP-IDF's timer, restart, random numbers, the flash's unique
 * id, and the console on the S3's own USB, its Serial/JTAG port. And the start: ESP-IDF calls app_main from a task of
 * its own, the scheduler running, where the RP chips' C runtime calls main before it.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "chip.h"
#include "configuration.h"

#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "soc/gpio_reg.h"
#include "soc/soc.h"

// The console's buffers: out large enough for a snap's lines, as the RP chips' RTT has it; in for a whole command line
#define CHIP_CONSOLE_TX_BYTES 2048
#define CHIP_CONSOLE_RX_BYTES 256


uint64_t chip_time_us(void) {
    return (uint64_t) esp_timer_get_time();
}


/*
 * By the system timer, one for both cores. ESP-IDF's esp_rom_delay_us counts the cycles of the core it runs on, and a
 * task free to take either core may move to the other in the middle of it: the two counts are unrelated, and the wait
 * ends early. The EEPROM's 5 ms write cycle was cut to as little as 0.05 ms so, and the chip, still busy, refused the
 * next transfer (v2.1.4: "Charge: not stored by the update")
 */
void chip_busy_wait_us(uint32_t us) {
    const int64_t began = esp_timer_get_time();
    while (esp_timer_get_time() - began < (int64_t) us) {
        // the wait is the work
    }
}


static void chip_restart_now(void *arg) {
    (void) arg;
    esp_restart();
}


// A software restart, which keeps the RTC memory the trial's note lies in, as the RP chips' watchdog restart keeps
// their scratch registers. Later than now, by a timer: the caller goes on meanwhile, as the header says
void chip_restart(uint32_t after_ms) {
    if (after_ms == 0) {
        esp_restart();
    }
    static esp_timer_handle_t timer;
    if (timer == NULL) {
        const esp_timer_create_args_t args = {.callback = chip_restart_now, .name = "restart"};
        if (esp_timer_create(&args, &timer) != ESP_OK) {
            esp_restart();
        }
    }
    esp_timer_stop(timer);
    if (esp_timer_start_once(timer, (uint64_t) after_ms * 1000) != ESP_OK) {
        esp_restart();
    }
}


/*
 * The chip's id: the flash's unique id, 8 bytes, as the RP chips' is, so the unit's id (unit_id.c) is made the same
 * way on every chip
 */
void chip_id(uint8_t id[CHIP_ID_BYTES]) {
    uint64_t unique = 0;
    if (esp_flash_read_unique_chip_id(esp_flash_default_chip, &unique) != ESP_OK || unique == 0) {
        printf("Chip: the flash gave no unique id: every unit of this make would share one\n");
    }
    memcpy(id, &unique, CHIP_ID_BYTES);
}


uint32_t chip_random32(void) {
    return esp_random();
}


/*
 * The console: the S3's own USB, through ESP-IDF's driver (with its patched connection check,
 * components/esp_driver_usb_serial_jtag), which printf writes to once it is installed. It goes away while the chip
 * restarts and comes back within a second (ADR-007, gate 1)
 */
void chip_console_start(void) {
    usb_serial_jtag_driver_config_t config = {
        .tx_buffer_size = CHIP_CONSOLE_TX_BYTES,
        .rx_buffer_size = CHIP_CONSOLE_RX_BYTES,
    };
    if (usb_serial_jtag_driver_install(&config) == ESP_OK) {
        usb_serial_jtag_vfs_use_driver();
    }
    setvbuf(stdout, NULL, _IOLBF, 0);

    // What the chip has (ADR-007, M1): found at each start, never written down
    uint32_t flash_bytes = 0;
    esp_flash_get_physical_size(esp_flash_default_chip, &flash_bytes);
    printf("Chip: ESP32-S3, flash %lu KB, PSRAM %u KB, internal RAM free %u bytes\n",
           (unsigned long) (flash_bytes / 1024), (unsigned) (esp_psram_get_size() / 1024),
           (unsigned) heap_caps_get_free_size(MALLOC_CAP_INTERNAL));

    // The motors' pins as the bootloader left them (ADR-007, gate 4: its hook takes them): an output and its level
    // each, EN then STEP, the coarse motor's then the fine one's. Nothing of the firmware has touched them yet
    static const unsigned int pins[] = {COARSE_MOTOR_EN_PIN, COARSE_MOTOR_STEP_PIN, FINE_MOTOR_EN_PIN,
                                        FINE_MOTOR_STEP_PIN};
    char said[4][8];
    for (unsigned int idx = 0; idx < 4; idx += 1) {
        unsigned int pin = pins[idx];
        uint32_t enabled = REG_READ(pin < 32 ? GPIO_ENABLE_REG : GPIO_ENABLE1_REG) >> (pin % 32) & 1u;
        uint32_t level = REG_READ(pin < 32 ? GPIO_OUT_REG : GPIO_OUT1_REG) >> (pin % 32) & 1u;
        snprintf(said[idx], sizeof(said[idx]), "%s", enabled ? (level ? "high" : "low") : "input");
    }
    printf("Motor pins at the start: coarse EN %s STEP %s, fine EN %s STEP %s\n", said[0], said[1], said[2], said[3]);
}


int chip_console_read(uint32_t timeout_us) {
    uint8_t c;
    TickType_t ticks = timeout_us == 0 ? 0 : (TickType_t) ((timeout_us + 999) / 1000 * configTICK_RATE_HZ / 1000);
    if (timeout_us != 0 && ticks == 0) {
        ticks = 1;
    }
    return usb_serial_jtag_read_bytes(&c, 1, ticks) == 1 ? c : CHIP_CONSOLE_NONE;
}


// The driver waits for room for a line, so none is dropped for want of it
size_t chip_console_room(void) {
    return SIZE_MAX;
}


// The start-up, as the RP chips' C runtime calls it
int main(void);

void app_main(void) {
    main();
}
