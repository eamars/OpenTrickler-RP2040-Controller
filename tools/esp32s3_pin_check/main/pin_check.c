/*
 * ADR-007, gate 1: the ESP32-S3-Pico's pins, before any code of the firmware. A program of its own, outside src/.
 *
 * For each pin of the controller's map (ADR-007, "Our signals"), on the module bare or in the controller's socket:
 *   - how the start left it, read before anything here touches it: its IO_MUX function, pulls, input and output
 *     enables, and its level. The motors' pins sit so from power-on until a firmware takes them;
 *   - its pull test: an input with the chip's pull-up, then its pull-down, each settled 20 ms and read 50 times 1 ms
 *     apart. A pin nothing else holds follows both; one the controller pulls reads against one of them every time,
 *     and a line a part sends on (the scale's) some of the time. Each report watches the reset
 *     button and the display's reset again, read after 1 ms and 20 ms of each pull;
 *   - its drive test, only on a pin the firmware drives itself (an output, or the EEPROM's I2C): driven high for
 *     10 us and read back, then low. Too short for a servo to move, and the motors' EN pins are only ever driven
 *     high (the drivers off), first of all, so a STEP pin's pulse moves no motor;
 *   - and GPIO33 to 37, which Waveshare's page gives to an octal PSRAM: taken as plain pins, SDA toggled with SCL
 *     held low (no I2C start can form), while the PSRAM, set up as quad, is written and read back whole.
 *
 * Every result is a line starting with '@' on the console (the S3's own USB, COM9 on the bench), printed at the start
 * and again every 5 s, ending with a verdict: each pin read as it should where the module sits (bare, every pin free
 * but the module's LED; in the V2.1 controller's socket, told by the EEPROM's pull-ups, as the controller's netlist
 * says), every level it was driven to read back, and the PSRAM whole. Its time since the start shows whether opening
 * a port restarted the chip. Nothing is written to flash or eFuses by it.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "esp_psram.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

typedef enum {
    PIN_OUT = 0,        // the firmware drives it: drive test
    PIN_EN,             // a motor driver's EN: only ever driven high (off)
    PIN_I2C,            // the EEPROM's bus: drive test, pulled up on the controller
    PIN_IN,             // the firmware reads it: pull test only
} pin_role_t;

// What a pin's pull test should read: nothing holds it, or something pulls or drives it high, or low
typedef enum {
    EXPECT_FREE = 0,
    EXPECT_HIGH,
    EXPECT_LOW,
    EXPECT_DRIVEN,      // driven by a part that sends: high or low, whichever it sends at the time
    EXPECT_ANY,         // not judged by its pulls: its drive test is what counts
} pin_expect_t;

static const char *const expect_names[] = {"free", "high", "low", "driven", "any"};

#define PULL_SETTLE_MS 20
#define PULL_SAMPLES 50          // 1 ms apart

typedef struct {
    uint8_t gpio;
    const char *signal;
    pin_role_t role;
    pin_expect_t in_socket;     // in the V2.1 controller's socket: by its netlist, the module's schematic, or measured
} pin_t;

// ADR-007's table: the controller's signal on each ESP32-S3 pin of the Pico socket, and the module's own LED. Bare,
// every pin is free but the LED's, which the module pulls up (R19, 10k)
static const pin_t pins[] = {
    {11, "scale_tx", PIN_OUT, EXPECT_FREE},
    {12, "scale_rx", PIN_IN, EXPECT_DRIVEN},        // the MAX3232's receiver output: the scale's frames
    {13, "coarse_dir", PIN_OUT, EXPECT_FREE},
    {14, "coarse_step", PIN_OUT, EXPECT_FREE},
    {17, "coarse_en", PIN_EN, EXPECT_ANY},          // driven high only: not pull-tested
    {15, "tmc_tx", PIN_OUT, EXPECT_LOW},            // through 1k to the drivers' PDN_UART, each pulled down
    {16, "tmc_rx", PIN_IN, EXPECT_LOW},
    {18, "fine_dir", PIN_OUT, EXPECT_FREE},
    {33, "fine_step", PIN_OUT, EXPECT_FREE},
    {34, "fine_en", PIN_EN, EXPECT_ANY},
    {35, "eeprom_sda", PIN_I2C, EXPECT_HIGH},       // R5, 10k to 3V3
    {36, "eeprom_scl", PIN_I2C, EXPECT_HIGH},       // R6, 10k to 3V3
    {37, "button_rst", PIN_IN, EXPECT_FREE},
    {38, "neopixel", PIN_OUT, EXPECT_LOW},          // R16, 4.7k to ground at the buffer
    {40, "encoder_a", PIN_IN, EXPECT_FREE},
    {39, "encoder_b", PIN_IN, EXPECT_FREE},
    {41, "display_cs", PIN_OUT, EXPECT_FREE},
    {1, "display_sck", PIN_OUT, EXPECT_FREE},
    {2, "display_mosi", PIN_OUT, EXPECT_FREE},
    {4, "display_a0", PIN_OUT, EXPECT_FREE},
    {5, "display_reset", PIN_OUT, EXPECT_FREE},     // a capacitor on it, as on the reset button (watched 2026-11-29)
    {6, "encoder_button", PIN_IN, EXPECT_FREE},
    {7, "servo0", PIN_OUT, EXPECT_LOW},             // R14, 4.7k to ground at the buffer
    {8, "servo1", PIN_OUT, EXPECT_LOW},             // R13
    {9, "led_pwm3", PIN_OUT, EXPECT_LOW},           // R15
    {10, "pico_adc_vref", PIN_IN, EXPECT_FREE},     // the Pico's ADC_VREF: not connected on V2.1
    {21, "module_led", PIN_OUT, EXPECT_ANY},        // the LED's input through R19 (10k): a weak pull-up, read either
                                                    // way under the chip's pull-down (watched 2026-11-29)
};
#define PIN_COUNT (sizeof(pins) / sizeof(pins[0]))

typedef struct {
    gpio_io_config_t at_start;
    int level_at_start;         // -1: its input was off, so no level could be read
    int up_lows;                // of PULL_SAMPLES read under the pull-up, how many low; -1: not pull-tested
    int down_highs;             // of PULL_SAMPLES read under the pull-down, how many high
    int drive_high_reads;       // -1: not driven
    int drive_low_reads;
} pin_result_t;

static pin_result_t results[PIN_COUNT];

static uint32_t psram_bytes_tested;
static uint32_t psram_errors;
static uint32_t sda_toggles;

static const gpio_num_t en_pins[] = {17, 34};
static const gpio_num_t step_pins[] = {14, 33};

static void pin_check_input(gpio_num_t gpio, bool pull_up, bool pull_down) {
    gpio_config_t config = {
        .pin_bit_mask = 1ULL << gpio,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = pull_up ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = pull_down ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&config);
}

static void pin_check_output(gpio_num_t gpio, int level) {
    gpio_set_level(gpio, level);
    gpio_config_t config = {
        .pin_bit_mask = 1ULL << gpio,
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&config);
    gpio_set_level(gpio, level);
}

// The motors' drivers off and their STEP pins low, before anything else is driven
static void pin_check_motors_safe(void) {
    for (size_t i = 0; i < sizeof(en_pins) / sizeof(en_pins[0]); i++) {
        pin_check_output(en_pins[i], 1);
    }
    for (size_t i = 0; i < sizeof(step_pins) / sizeof(step_pins[0]); i++) {
        pin_check_output(step_pins[i], 0);
    }
}

static bool pin_check_is_motor_safe_pin(gpio_num_t gpio) {
    for (size_t i = 0; i < sizeof(en_pins) / sizeof(en_pins[0]); i++) {
        if (en_pins[i] == gpio) {
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(step_pins) / sizeof(step_pins[0]); i++) {
        if (step_pins[i] == gpio) {
            return true;
        }
    }
    return false;
}

// A pin back where the tests leave it: a motor's pin in its safe state, any other an input with no pull
static void pin_check_leave(gpio_num_t gpio) {
    if (pin_check_is_motor_safe_pin(gpio)) {
        pin_check_motors_safe();
    } else {
        pin_check_input(gpio, false, false);
    }
}

static void pin_check_one(size_t index) {
    const pin_t *pin = &pins[index];
    pin_result_t *result = &results[index];
    gpio_num_t gpio = (gpio_num_t) pin->gpio;

    if (pin->role == PIN_EN) {
        // An EN pin's pull test would pull the driver's EN low against its module's own pull: driven high only
        result->up_lows = -1;
        result->down_highs = -1;
        pin_check_output(gpio, 1);
        esp_rom_delay_us(10);
        result->drive_high_reads = gpio_get_level(gpio);
        result->drive_low_reads = -1;
        pin_check_leave(gpio);
        return;
    }

    // 20 ms for a pull to settle: the 12864's reset button has a capacitor that the chip's pull takes some ms to move
    // (watched 2026-11-29: 1 ms read the level before)
    // Then PULL_SAMPLES reads, 1 ms apart: a line a part sends on (the scale's) goes against a pull some of the time
    pin_check_input(gpio, true, false);
    vTaskDelay(pdMS_TO_TICKS(PULL_SETTLE_MS));
    result->up_lows = 0;
    for (int i = 0; i < PULL_SAMPLES; i++) {
        result->up_lows += gpio_get_level(gpio) ? 0 : 1;
        esp_rom_delay_us(1000);
    }
    pin_check_input(gpio, false, true);
    vTaskDelay(pdMS_TO_TICKS(PULL_SETTLE_MS));
    result->down_highs = 0;
    for (int i = 0; i < PULL_SAMPLES; i++) {
        result->down_highs += gpio_get_level(gpio) ? 1 : 0;
        esp_rom_delay_us(1000);
    }

    result->drive_high_reads = -1;
    result->drive_low_reads = -1;
    if (pin->role == PIN_OUT || pin->role == PIN_I2C) {
        pin_check_output(gpio, 1);
        esp_rom_delay_us(10);
        result->drive_high_reads = gpio_get_level(gpio);
        gpio_set_level(gpio, 0);
        esp_rom_delay_us(10);
        result->drive_low_reads = gpio_get_level(gpio);
    }
    pin_check_leave(gpio);
}

// SDA toggled with SCL held low: no edge of SDA while SCL is high, so no I2C start or stop can form
static volatile bool psram_test_running;

static void pin_check_toggle_task(void *arg) {
    (void) arg;
    pin_check_output(GPIO_NUM_36, 0);
    pin_check_output(GPIO_NUM_35, 1);
    int level = 1;
    while (psram_test_running) {
        level = !level;
        gpio_set_level(GPIO_NUM_35, level);
        sda_toggles++;
        esp_rom_delay_us(5);
        if ((sda_toggles & 0x3ff) == 0) {
            vTaskDelay(1);
        }
    }
    gpio_set_level(GPIO_NUM_35, 1);
    pin_check_input(GPIO_NUM_35, false, false);
    pin_check_input(GPIO_NUM_36, false, false);
    vTaskDelete(NULL);
}

static void pin_check_psram(void) {
    size_t size = esp_psram_get_size();
    if (size == 0) {
        return;
    }
    // Every free byte the PSRAM's heap can give in one piece, at most its size: past the 32 KB data cache, so the
    // pattern is written to the PSRAM and read back from it
    size_t bytes = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) & ~(size_t) 3;
    uint32_t *words = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
    if (words == NULL) {
        return;
    }
    // 37 (the reset button) and 34 (fine EN) taken as plain pins too: an input with its pull-up, and high
    pin_check_input(GPIO_NUM_37, true, false);
    pin_check_motors_safe();

    psram_test_running = true;
    xTaskCreatePinnedToCore(pin_check_toggle_task, "toggle", 4096, NULL, 5, NULL, 1);
    size_t count = bytes / 4;
    for (int pass = 0; pass < 4; pass++) {
        for (size_t i = 0; i < count; i++) {
            words[i] = (uint32_t) (i * 2654435761u) ^ ((uint32_t) pass * 0x5a5a5a5au);
        }
        for (size_t i = 0; i < count; i++) {
            if (words[i] != ((uint32_t) (i * 2654435761u) ^ ((uint32_t) pass * 0x5a5a5a5au))) {
                psram_errors++;
            }
        }
        psram_bytes_tested += bytes;
        vTaskDelay(1);
    }
    psram_test_running = false;
    vTaskDelay(pdMS_TO_TICKS(10));
    heap_caps_free(words);
    pin_check_input(GPIO_NUM_37, false, false);
}

static const char *pin_check_bit(int value) {
    return value < 0 ? "-" : (value ? "1" : "0");
}

// What the pull test found: free when no read went against either pull, high or low when every read under the other
// pull did, driven when some did (a part sending on it); any when it was not pull-tested
static pin_expect_t pin_check_found(size_t index) {
    const pin_result_t *r = &results[index];
    if (r->up_lows < 0) {
        return EXPECT_ANY;
    }
    if (r->up_lows == 0 && r->down_highs == 0) {
        return EXPECT_FREE;
    }
    if (r->up_lows == 0 && r->down_highs == PULL_SAMPLES) {
        return EXPECT_HIGH;
    }
    if (r->up_lows == PULL_SAMPLES && r->down_highs == 0) {
        return EXPECT_LOW;
    }
    return EXPECT_DRIVEN;
}

// In the controller's socket when the EEPROM's bus is pulled up; bare otherwise
static bool pin_check_in_socket(void) {
    for (size_t i = 0; i < PIN_COUNT; i++) {
        if (pins[i].role == PIN_I2C && pin_check_found(i) != EXPECT_HIGH) {
            return false;
        }
    }
    return true;
}

// As expected where the module sits, and every level it was driven to read back
static bool pin_check_ok(size_t index, bool in_socket) {
    const pin_result_t *r = &results[index];
    pin_expect_t expect = in_socket ? pins[index].in_socket
                                    : ((pins[index].gpio == 21 || pins[index].role == PIN_EN) ? EXPECT_ANY : EXPECT_FREE);
    bool drive = (r->drive_high_reads < 0 || r->drive_high_reads == 1) &&
                 (r->drive_low_reads < 0 || r->drive_low_reads == 0);
    pin_expect_t found = pin_check_found(index);
    bool as_expected = expect == EXPECT_ANY || found == expect ||
                       (expect == EXPECT_DRIVEN && (found == EXPECT_HIGH || found == EXPECT_LOW));
    return as_expected && drive;
}

static void pin_check_report(void) {
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint8_t mac[6];
    esp_efuse_mac_get_default(mac);
    printf("@chip model=%d revision=%u.%u cores=%u mac=%02x:%02x:%02x:%02x:%02x:%02x\n", chip.model,
           chip.revision / 100, chip.revision % 100, chip.cores, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    uint32_t flash_physical = 0;
    uint32_t flash_header = 0;
    esp_flash_get_physical_size(NULL, &flash_physical);
    esp_flash_get_size(NULL, &flash_header);
    printf("@flash physical_kb=%lu header_kb=%lu\n", (unsigned long) (flash_physical / 1024),
           (unsigned long) (flash_header / 1024));

    printf("@psram found=%d size_kb=%u tested_kb=%lu errors=%lu sda_toggles=%lu\n", esp_psram_is_initialized(),
           (unsigned) (esp_psram_get_size() / 1024), (unsigned long) (psram_bytes_tested / 1024),
           (unsigned long) psram_errors, (unsigned long) sda_toggles);
    printf("@ram internal_free=%u internal_largest=%u psram_free=%u\n",
           (unsigned) heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
           (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
           (unsigned) heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

    bool in_socket = pin_check_in_socket();
    unsigned int pins_ok = 0;
    for (size_t i = 0; i < PIN_COUNT; i++) {
        const pin_result_t *r = &results[i];
        const gpio_io_config_t *s = &r->at_start;
        pin_expect_t found = pin_check_found(i);
        bool ok = pin_check_ok(i, in_socket);
        pins_ok += ok ? 1 : 0;
        printf("@pin gpio=%u signal=%s start_fun=%u start_pu=%u start_pd=%u start_ie=%u start_oe=%u start_level=%s "
               "up_lows=%d down_highs=%d of=%d drive_high=%s drive_low=%s found=%s ok=%s\n",
               pins[i].gpio, pins[i].signal, s->fun_sel, s->pu, s->pd, s->ie, s->oe,
               pin_check_bit(r->level_at_start), r->up_lows, r->down_highs, PULL_SAMPLES,
               pin_check_bit(r->drive_high_reads), pin_check_bit(r->drive_low_reads), expect_names[found],
               ok ? "yes" : "no");
    }
    bool psram_whole = esp_psram_is_initialized() && psram_errors == 0 && psram_bytes_tested > 0;
    printf("@verdict %s place=%s pins_ok=%u/%u psram=%s up_ms=%lld\n",
           (pins_ok == PIN_COUNT && psram_whole) ? "PASS" : "FAIL", in_socket ? "socket" : "bare", pins_ok,
           (unsigned int) PIN_COUNT, psram_whole ? "whole" : "failed", (long long) (esp_timer_get_time() / 1000));
}

// A pin read again with its pulls, after 1 ms and after 20 ms, and with none after 20 ms: whether a reading moves
static void pin_check_watch(gpio_num_t gpio) {
    int reads[5];
    pin_check_input(gpio, true, false);
    esp_rom_delay_us(1000);
    reads[0] = gpio_get_level(gpio);
    vTaskDelay(pdMS_TO_TICKS(20));
    reads[1] = gpio_get_level(gpio);
    pin_check_input(gpio, false, true);
    esp_rom_delay_us(1000);
    reads[2] = gpio_get_level(gpio);
    vTaskDelay(pdMS_TO_TICKS(20));
    reads[3] = gpio_get_level(gpio);
    pin_check_input(gpio, false, false);
    vTaskDelay(pdMS_TO_TICKS(20));
    reads[4] = gpio_get_level(gpio);
    printf("@watch gpio=%u up_1ms=%d up_20ms=%d down_1ms=%d down_20ms=%d no_pull=%d up_ms=%lld\n", gpio, reads[0],
           reads[1], reads[2], reads[3], reads[4], (long long) (esp_timer_get_time() / 1000));
}

void app_main(void) {
    // How the start left each pin, before anything here touches one
    for (size_t i = 0; i < PIN_COUNT; i++) {
        gpio_get_io_config((gpio_num_t) pins[i].gpio, &results[i].at_start);
        results[i].level_at_start = results[i].at_start.ie ? gpio_get_level((gpio_num_t) pins[i].gpio) : -1;
    }
    pin_check_motors_safe();

    for (size_t i = 0; i < PIN_COUNT; i++) {
        pin_check_one(i);
    }
    pin_check_psram();

    while (true) {
        pin_check_report();
        pin_check_watch(GPIO_NUM_37);
        pin_check_watch(GPIO_NUM_5);
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
