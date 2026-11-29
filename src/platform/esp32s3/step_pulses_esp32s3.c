/*
 * The step pulses of the motors on the ESP32-S3 (step_pulses.h; ADR-007, gate 4): an RMT channel a motor makes them,
 * a PCNT unit counts them on the STEP pin.
 *
 * As on the RP chips, only the steps fed are made: each feed queues a segment of STEPS_SEGMENT_MS at least, one being
 * made and one waiting at most, and a channel nobody feeds runs dry within two segments.
 *
 * A segment is one or more RMT transactions, each a single symbol the RMT repeats by its own loop count:
 * - a rate whose half period a symbol's half holds (from some 1,221 steps a second at this clock): one transaction,
 *   the step's symbol repeated a step at a time. The RMT never asks for more symbols while it runs, so a late
 *   interrupt cannot make steps that were not fed (a ping-pong refill that came late would repeat old ones);
 * - a slower rate: each step its high, at most a symbol's half (409 us), and the start of its low in one symbol, then
 *   the rest of its low as a looped low symbol and a remainder. Every transaction ends low, so the gap between two
 *   only lengthens a low: STEP is never left high, by a gap or by a stop.
 *
 * A stop is the RP chips' too: what is being made is cut, and what waits is dropped. ESP-IDF's driver keeps a waiting
 * transaction across its channel's disable and starts it at the enable, so a stop turns each waiting one's symbol
 * into a blink of low first: the encoder copies a transaction's symbol only when it starts. A direction is changed
 * only after a stop (motors.c), so no step of the old direction follows it.
 */
#include "step_pulses.h"

#include <math.h>
#include <stdio.h>

#include "driver/pulse_cnt.h"
#include "driver/rmt_tx.h"
#include "esp_attr.h"
#include "esp_rom_gpio.h"
#include "soc/gpio_reg.h"
#include "soc/gpio_sig_map.h"
#include "soc/soc.h"

#define STEPS_TICK_HZ (80 * 1000 * 1000)    // the RMT's clock, undivided: 12.5 ns
#define STEPS_HALF_MOST 32767u              // the longest half a symbol holds, in ticks
#define STEPS_HALF_LEAST 9u                 // the TMC2209 wants 100 ns each of high and low
#define STEPS_MIN_RATE 0.05f                // a rate under this is a stop, as on the RP chips
#define STEPS_SLOTS 32                      // transactions under way at most, a stop's blinks among them
#define STEPS_SEGMENT_MOST 9                // a segment's transactions at most: three slow steps of three
#define STEPS_SEGMENT_TICKS ((uint32_t) (STEPS_TICK_HZ / 1000 * STEP_PULSES_SEGMENT_MS))

typedef struct {
    bool is_init;
    rmt_channel_handle_t channel;
    rmt_encoder_handle_t encoder;
    pcnt_unit_handle_t counter;
    unsigned int step_pin;

    volatile float rate_asked;      // steps a second, set by anyone
    float rate_fed;                 // what the last segment was fed at, after rounding to the clock
    bool running;                   // a segment has been fed since the last stop
    uint32_t steps_fed;
    uint32_t underruns;

    // Each transaction's symbol, kept until it starts: transaction n's is slots[n % STEPS_SLOTS]
    rmt_symbol_word_t slots[STEPS_SLOTS];
    uint32_t queued;                // transactions handed to the driver
    volatile uint32_t done;         // ... and finished, counted by the driver's interrupt
    uint32_t segment_ends[2];       // `queued` at each segment's end, the oldest first
    unsigned int segments;          // segments under way
} steps_channel_t;

static steps_channel_t steps_channels[STEP_PULSES_CHANNELS];


static bool IRAM_ATTR steps_on_done(rmt_channel_handle_t channel, const rmt_tx_done_event_data_t *data, void *ctx) {
    (void) channel;
    (void) data;
    ((steps_channel_t *) ctx)->done += 1;
    return false;
}


bool step_pulses_init(unsigned int channel, unsigned int step_pin) {
    if (channel >= STEP_PULSES_CHANNELS) {
        return false;
    }
    steps_channel_t *ch = &steps_channels[channel];
    rmt_tx_channel_config_t config = {
        .gpio_num = (gpio_num_t) step_pin,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = STEPS_TICK_HZ,
        .mem_block_symbols = 48,
        .trans_queue_depth = STEPS_SLOTS,
    };
    rmt_copy_encoder_config_t copy = {};
    rmt_tx_event_callbacks_t callbacks = {.on_trans_done = steps_on_done};
    if (rmt_new_tx_channel(&config, &ch->channel) != ESP_OK) {
        printf("Step pulses: no RMT channel free for channel %u\n", channel);
        return false;
    }
    if (rmt_new_copy_encoder(&copy, &ch->encoder) != ESP_OK ||
        rmt_tx_register_event_callbacks(ch->channel, &callbacks, ch) != ESP_OK || rmt_enable(ch->channel) != ESP_OK) {
        printf("Step pulses: channel %u's RMT not set up\n", channel);
        rmt_del_channel(ch->channel);
        return false;
    }
    ch->step_pin = step_pin;

    // The counter: a rising edge a step. Without one the steps fed stand in for the steps made
    pcnt_unit_config_t unit = {.low_limit = -1, .high_limit = 32767, .flags.accum_count = 1};
    pcnt_chan_config_t pin = {.edge_gpio_num = (int) step_pin, .level_gpio_num = -1};
    pcnt_glitch_filter_config_t filter = {.max_glitch_ns = 50};
    pcnt_channel_handle_t edges;
    if (pcnt_new_unit(&unit, &ch->counter) != ESP_OK) {
        ch->counter = NULL;
    }
    else if (pcnt_new_channel(ch->counter, &pin, &edges) != ESP_OK ||
             pcnt_channel_set_edge_action(edges, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_HOLD) !=
                 ESP_OK ||
             pcnt_unit_set_glitch_filter(ch->counter, &filter) != ESP_OK ||
             pcnt_unit_add_watch_point(ch->counter, unit.high_limit) != ESP_OK ||
             pcnt_unit_enable(ch->counter) != ESP_OK || pcnt_unit_clear_count(ch->counter) != ESP_OK ||
             pcnt_unit_start(ch->counter) != ESP_OK) {
        pcnt_del_unit(ch->counter);
        ch->counter = NULL;
    }
    if (ch->counter == NULL) {
        printf("Step pulses: no counter free to count channel %u's steps\n", channel);
    }

    ch->is_init = true;
    return true;
}


void step_pulses_set_rate(unsigned int channel, float steps_per_s) {
    if (channel < STEP_PULSES_CHANNELS) {
        steps_channels[channel].rate_asked = fabsf(steps_per_s);
    }
}


float step_pulses_get_rate(unsigned int channel) {
    return channel < STEP_PULSES_CHANNELS ? steps_channels[channel].rate_fed : 0.0f;
}


// One transaction: `symbol` sent `times` times, ending low
static void steps_queue(steps_channel_t *ch, rmt_symbol_word_t symbol, uint32_t times) {
    rmt_symbol_word_t *slot = &ch->slots[ch->queued % STEPS_SLOTS];
    *slot = symbol;
    rmt_transmit_config_t send = {.loop_count = (int) times, .flags.eot_level = 0};
    rmt_transmit(ch->channel, ch->encoder, slot, sizeof(*slot), &send);
    ch->queued += 1;
}


// Stop now: what is being made is cut, what waits made a blink of low, STEP low
static void steps_stop(steps_channel_t *ch) {
    rmt_disable(ch->channel);
    // The transaction cut never reports its end; the interrupt is off now, so `done` holds still
    if (ch->done != ch->queued) {
        ch->done += 1;
    }
    for (uint32_t idx = ch->done; idx != ch->queued; idx += 1) {
        ch->slots[idx % STEPS_SLOTS] = (rmt_symbol_word_t) {.level0 = 0, .duration0 = 1, .level1 = 0, .duration1 = 1};
    }
    rmt_enable(ch->channel);
    ch->segments = 0;
    ch->running = false;
    ch->rate_fed = 0.0f;
}


static void steps_feed_channel(steps_channel_t *ch) {
    float rate = ch->rate_asked;

    if (!(rate >= STEPS_MIN_RATE)) {        // also a rate that is not a number
        if (ch->running) {
            steps_stop(ch);
        }
        return;
    }

    // The segments made since the last feed
    while (ch->segments > 0 && (int32_t) (ch->done - ch->segment_ends[0]) >= 0) {
        ch->segment_ends[0] = ch->segment_ends[1];
        ch->segments -= 1;
    }
    // One segment waits at most: a new rate is on the pin within two segments. And room for the slowest segment's
    // transactions beside those under way, a stop's blinks among them: a slot is reused only once its transaction
    // has started, and the driver's queue never fills, which would hold up this feed
    if (ch->segments >= 2 || ch->queued - ch->done > STEPS_SLOTS - STEPS_SEGMENT_MOST) {
        return;
    }
    // Nothing being made while the channel runs: the pulses have paused for want of feed
    if (ch->running && ch->segments == 0) {
        ch->underruns += 1;
    }

    // The period in ticks, at least the shortest the driver takes; as many steps as last a segment at least
    float period_ticks = (float) STEPS_TICK_HZ / rate;
    uint32_t period = period_ticks >= 4294967040.0f ? UINT32_MAX : (uint32_t) lroundf(period_ticks);
    if (period < 2 * STEPS_HALF_LEAST) {
        period = 2 * STEPS_HALF_LEAST;
    }
    uint32_t steps = (STEPS_SEGMENT_TICKS + period - 1) / period;

    if (period <= 2 * STEPS_HALF_MOST) {
        // A step a symbol, high half the time, looped
        uint32_t high = period / 2;
        steps_queue(ch, (rmt_symbol_word_t) {.level0 = 1, .duration0 = high, .level1 = 0, .duration1 = period - high},
                    steps);
    }
    else {
        for (uint32_t step = 0; step < steps; step += 1) {
            uint32_t high = period / 2 > STEPS_HALF_MOST ? STEPS_HALF_MOST : period / 2;
            uint32_t low = period - high;
            uint32_t first_low = low > STEPS_HALF_MOST ? STEPS_HALF_MOST : low;
            steps_queue(ch, (rmt_symbol_word_t) {.level0 = 1, .duration0 = high, .level1 = 0, .duration1 = first_low},
                        1);
            low -= first_low;
            uint32_t whole = low / (2 * STEPS_HALF_MOST);
            if (whole > 0) {
                steps_queue(ch, (rmt_symbol_word_t) {.level0 = 0, .duration0 = STEPS_HALF_MOST, .level1 = 0,
                                                     .duration1 = STEPS_HALF_MOST},
                            whole);
            }
            uint32_t rest = low - whole * 2 * STEPS_HALF_MOST;
            if (rest >= 2) {
                steps_queue(ch, (rmt_symbol_word_t) {.level0 = 0, .duration0 = rest / 2, .level1 = 0,
                                                     .duration1 = rest - rest / 2},
                            1);
            }
        }
    }
    ch->segment_ends[ch->segments] = ch->queued;
    ch->segments += 1;

    ch->steps_fed += steps;
    ch->rate_fed = (float) STEPS_TICK_HZ / (float) period;
    ch->running = true;
}


void step_pulses_feed(void) {
    for (unsigned int channel = 0; channel < STEP_PULSES_CHANNELS; channel += 1) {
        if (steps_channels[channel].is_init) {
            steps_feed_channel(&steps_channels[channel]);
        }
    }
}


void step_pulses_get_stats(unsigned int channel, step_pulses_stats_t *stats) {
    steps_channel_t *ch = &steps_channels[channel];
    stats->steps_fed = ch->steps_fed;
    stats->underruns = ch->underruns;
    stats->counted_on_pin = ch->counter != NULL;
    stats->steps_made = ch->steps_fed;
    int count;
    if (ch->counter != NULL && pcnt_unit_get_count(ch->counter, &count) == ESP_OK) {
        stats->steps_made = (uint32_t) count;
    }
}


void step_pulses_fault_stop(void) {
    // Registers and the ROM only: this runs in a fault, with nothing of the firmware to rely on. Each STEP pin is
    // taken from its RMT channel and driven low: whatever the RMT does after, no pulse reaches the pin
    for (unsigned int channel = 0; channel < STEP_PULSES_CHANNELS; channel += 1) {
        steps_channel_t *ch = &steps_channels[channel];
        if (ch->is_init) {
            uint32_t pin = ch->step_pin;
            REG_WRITE(pin < 32 ? GPIO_OUT_W1TC_REG : GPIO_OUT1_W1TC_REG, 1u << (pin % 32));
            esp_rom_gpio_connect_out_signal(pin, SIG_GPIO_OUT_IDX, false, false);
        }
    }
}
