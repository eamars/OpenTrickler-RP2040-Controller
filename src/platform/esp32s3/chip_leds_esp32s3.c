/*
 * Strips of WS2812 LEDs on the ESP32-S3 (chip_leds.h; ADR-007, gate 3), each on an RMT channel of its own.
 *
 * The interface sends a strip's LEDs one at a time, as the RP chips' PIO takes them, each word into a queue the PIO
 * shifts out with no gap. An RMT transmission is a whole frame, and a gap between two of them longer than a few
 * microseconds latches the strip there: the LEDs after it would take the first ones' colours. So each strip's LEDs are
 * gathered as they are put, and sent as one frame once no LED has been put for CHIP_LEDS_QUIET_US, by a timer: the
 * puts of one update come back to back. Each frame ends with the strip's latch, the line low for CHIP_LEDS_LATCH_US.
 *
 * The bits at 800 kHz as ws2812.pio sends them: a 1 is high 7 and low 3 of its 10 eighths of a microsecond, a 0 high 2
 * and low 8. An RGBW LED's white is sent as 0, as on the RP chips.
 */
#include "chip_leds.h"

#include <stddef.h>
#include <string.h>

#include "driver/rmt_tx.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define CHIP_LEDS_MOST 16               // LEDs in a frame: PWM3's longest chain (neopixel_led.h)
#define CHIP_LEDS_QUIET_US 1000u        // no put for this long: the frame is whole
#define CHIP_LEDS_LATCH_US 300u         // a WS2812's latch: 50 us for the first, 280 us for the newest
#define CHIP_LEDS_TICK_HZ (8 * 1000 * 1000)

typedef struct {
    rmt_channel_handle_t channel;
    rmt_encoder_handle_t encoder;
    esp_timer_handle_t timer;
    SemaphoreHandle_t sending;          // one frame built at a time: the timer's, or a put's when the frame is full
    portMUX_TYPE lock;                  // the words gathered
    bool rgbw;
    uint32_t words[CHIP_LEDS_MOST];
    size_t count;
    rmt_symbol_word_t symbols[CHIP_LEDS_MOST * 32 + 1];   // what the RMT sends, kept until it is sent
} chip_leds_strip_t;

static chip_leds_strip_t chip_leds_strips[CHIP_LEDS_STRIPS];

static const rmt_symbol_word_t chip_leds_one = {.level0 = 1, .duration0 = 7, .level1 = 0, .duration1 = 3};
static const rmt_symbol_word_t chip_leds_zero = {.level0 = 1, .duration0 = 2, .level1 = 0, .duration1 = 8};
static const rmt_symbol_word_t chip_leds_latch = {
    .level0 = 0, .duration0 = CHIP_LEDS_LATCH_US * 4, .level1 = 0, .duration1 = CHIP_LEDS_LATCH_US * 4};


// The words gathered sent as one frame, after the last frame has gone
static void chip_leds_send(chip_leds_strip_t *strip) {
    xSemaphoreTake(strip->sending, portMAX_DELAY);
    uint32_t words[CHIP_LEDS_MOST];
    portENTER_CRITICAL(&strip->lock);
    size_t count = strip->count;
    memcpy(words, strip->words, count * sizeof(words[0]));
    strip->count = 0;
    portEXIT_CRITICAL(&strip->lock);

    if (count > 0) {
        rmt_tx_wait_all_done(strip->channel, -1);       // its symbols are the last frame's until it is out
        size_t used = 0;
        unsigned int bits = strip->rgbw ? 32 : 24;
        for (size_t led = 0; led < count; led += 1) {
            uint32_t word = words[led] << 8u;           // the LED's 24 at the top, its white after them 0
            for (unsigned int bit = 0; bit < bits; bit += 1) {
                strip->symbols[used++] = (word & (1u << (31 - bit))) != 0 ? chip_leds_one : chip_leds_zero;
            }
        }
        strip->symbols[used++] = chip_leds_latch;
        rmt_transmit_config_t once = {.loop_count = 0};
        rmt_transmit(strip->channel, strip->encoder, strip->symbols, used * sizeof(rmt_symbol_word_t), &once);
    }
    xSemaphoreGive(strip->sending);
}


static void chip_leds_quiet(void *arg) {
    chip_leds_send((chip_leds_strip_t *) arg);
}


bool chip_leds_open(unsigned int strip, unsigned int pin, bool rgbw) {
    if (strip >= CHIP_LEDS_STRIPS || chip_leds_strips[strip].channel != NULL) {
        return false;
    }
    chip_leds_strip_t *open = &chip_leds_strips[strip];
    open->lock = (portMUX_TYPE) portMUX_INITIALIZER_UNLOCKED;
    open->rgbw = rgbw;
    rmt_tx_channel_config_t config = {
        .gpio_num = (gpio_num_t) pin,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = CHIP_LEDS_TICK_HZ,
        .mem_block_symbols = 48,
        .trans_queue_depth = 2,
    };
    rmt_copy_encoder_config_t copy = {};
    esp_timer_create_args_t quiet = {.callback = chip_leds_quiet, .arg = open, .name = "leds"};
    open->sending = xSemaphoreCreateMutex();
    if (open->sending == NULL || rmt_new_tx_channel(&config, &open->channel) != ESP_OK) {
        open->channel = NULL;
        return false;
    }
    if (rmt_new_copy_encoder(&copy, &open->encoder) != ESP_OK || rmt_enable(open->channel) != ESP_OK ||
        esp_timer_create(&quiet, &open->timer) != ESP_OK) {
        rmt_del_channel(open->channel);
        open->channel = NULL;
        return false;
    }
    return true;
}


void chip_leds_put(unsigned int strip, uint32_t bits) {
    if (strip >= CHIP_LEDS_STRIPS || chip_leds_strips[strip].channel == NULL) {
        return;
    }
    chip_leds_strip_t *open = &chip_leds_strips[strip];
    // A frame already full is sent now: the strip takes more LEDs than it has
    if (open->count >= CHIP_LEDS_MOST) {
        chip_leds_send(open);
    }
    portENTER_CRITICAL(&open->lock);
    open->words[open->count++] = bits & 0xFFFFFFu;
    portEXIT_CRITICAL(&open->lock);
    if (esp_timer_restart(open->timer, CHIP_LEDS_QUIET_US) != ESP_OK) {
        esp_timer_start_once(open->timer, CHIP_LEDS_QUIET_US);
    }
}
