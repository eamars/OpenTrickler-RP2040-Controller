#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <FreeRTOS.h>
#include <queue.h>
#include <task.h>
#include <semphr.h>
#include <math.h>

#include "activity.h"
#include "events.h"
#include "float_ring.h"
#include "scale.h"
#include "motors.h"
#include "charge_mode.h"
#include "charge_profiles.h"
#include "eeprom.h"
#include "neopixel_led.h"
#include "profile.h"
#include "common.h"
#include "gate.h"
#include "jobs.h"
#include "settings.h"
#include "charge_controller.h"
#include "charge_tuner.h"
#include "charge_verdict.h"
#include "charge_throws.h"
#include "chip.h"


charge_mode_config_t charge_mode_config;

// Scale related


const eeprom_charge_mode_data_t default_charge_mode_data = {
    .charge_mode_data_rev = 0,

    .coarse_stop_threshold = 5,
    .fine_stop_threshold = 0.03,

    .set_point_sd_margin = 0.02,
    .set_point_mean_margin = 0.02,
    .coarse_stop_gate_ratio = 0,   // NEW
    .coarse_stop_backoff_enable = false,    // v1.21 had none: a new feature is switched on (the owner, 2026-11-27)
    .coarse_stop_backoff_turns = 0.25f,
    .coarse_stop_backoff_speed_rps = 1.0f,
    .decimal_places = DP_2,

    // Precharges
    .precharge_enable = false,
    .precharge_time_ms = 1000,
    .precharge_speed_rps = 2,

    // LED related
    .neopixel_normal_charge_colour = RGB_COLOUR_GREEN,        // green
    .neopixel_under_charge_colour = RGB_COLOUR_YELLOW,        // yellow
    .neopixel_over_charge_colour = RGB_COLOUR_RED,            // red
    .neopixel_not_ready_colour = RGB_COLOUR_BLUE,             // blue

    // The calibration's cup: never calibrated
    .cup_capacity = -1.0f,
    .cup_weight = -1.0f,

    // ADR-009 step 2's two switches, off: a unit from v1.21 trickles as it did until the user turns them on (the owner,
    // 2026-11-27)
    .auto_tune = false,
    .forecast = false,

    // ADR-022: the fixed wait of every version before it, so an updated unit does as it did
    .precharge_delay_ms = 500,

    // ADR-025: the display's backlight keeps its own colour until the person turns it on
    .backlight_follows_status = false,

    // ADR-026: never set, the load gives it the fine stop threshold (charge_mode_set_acceptance)
    .acceptance_threshold = -1.0f,
};

// Configures
static char title_string[30];

static TickType_t charge_start_tick = 0;
static float last_charge_elapsed_seconds = 0.0f;
static volatile bool charge_timer_running = false;   // the live timer runs only while a throw does (ADR-013)
// The charge ended on a fault, of the scale or of a motor driver, in whatever state it was: its reason takes the
// title line, with no time beside it. Set where it ends, cleared when a charge starts (ADR-013, ADR-012 step 6)
static volatile bool charge_ended_on_fault = false;

/*
    The charge as API v1 reads it (ADR-003, gate 4): the throw's number, from 1 at each start of the unit; whether it
    is paused for readings (ADR-013); the last throw's outcome; and how the charge ended, for its event. Written by
    the charge's task alone.
*/
static volatile uint16_t charge_throw_number = 0;
static volatile bool charge_paused = false;
static volatile uint16_t charge_last_throw = 0;
static volatile event_result_t charge_last_result = EVENT_RESULT_NONE;
static volatile event_reason_t charge_last_reason = EVENT_REASON_NONE;
static volatile float charge_last_weight = NAN;
static volatile bool charge_last_simulated = false;
static bool charge_throw_simulated = false;     // the open throw's, as its record has it
static activity_by_t charge_end_by = ACTIVITY_BY_BUTTON;
static bool charge_stop_logged = false;     // the charge's stopped event is out: at its fault, or at its end


// A stop asked at the unit (the screen's Back, by button), by the API or by the console: each ends the charge (gate 4).
// The charge reads no button: the screen turns a press into a command (ADR-010, gate 2)
static bool charge_mode_stop_asked(void) {
    activity_by_t by;
    if (activity_take_stop(&by)) {
        charge_end_by = by;
        return true;
    }
    return false;
}


// The open record's whole time, while its pour's timer runs (ADR-016, gate 1)
static void charge_mode_record_elapsed(void) {
    charge_throw_t * record = charge_throws_current();
    if (record != NULL && charge_timer_running) {
        record->elapsed_s = (float) ((xTaskGetTickCount() - charge_start_tick) * portTICK_PERIOD_MS) / 1000.0f;
    }
}


// A pour ended short of its stop (a fault, a stop asked, in a pause too): the time it ran kept, for the screen and
// the record, and its timer stopped, so no later throw takes it (the release candidate's review, finding 1)
static void charge_mode_pour_ended(void) {
    if (charge_timer_running) {
        charge_mode_record_elapsed();
        last_charge_elapsed_seconds = (float)((xTaskGetTickCount() - charge_start_tick) * portTICK_PERIOD_MS) / 1000.0f;
        charge_timer_running = false;
    }
}


// A throw that is under way ends, short of its verdict: its event and its outcome (gate 4), and its record closed
static void charge_mode_throw_ended(event_reason_t reason, uint8_t motor, const char * fault) {
    if (!activity_in_throw()) {
        // Between throws no throw ends, but a fault ends the charge: `last.reason` says why, `last.result` stays the
        // last throw's verdict (api_v1.md; review C2)
        if (reason != EVENT_REASON_STOPPED) {
            charge_last_reason = reason;
        }
        return;
    }
    charge_paused = false;
    charge_last_throw = charge_throw_number;
    charge_last_simulated = charge_throw_simulated;
    charge_last_result = EVENT_RESULT_NONE;
    charge_last_reason = reason;
    charge_last_weight = scale_get_current_measurement();
    charge_mode_record_elapsed();
    charge_throws_close((uint8_t) EVENT_RESULT_NONE, (uint8_t) reason, charge_last_weight);
    event_t ended = {.source = EVENT_SOURCE_THROW, .kind = EVENT_ENDED, .reason = (uint8_t) reason,
                     .throw_number = charge_throw_number, .number = motor, .text = fault};
    events_add(&ended);
    activity_throw_end();
}


// The charge's end, logged once: at a fault, by the unit; else as it was stopped
static void charge_mode_log_stopped(activity_by_t by, event_reason_t reason) {
    if (charge_stop_logged) {
        return;
    }
    charge_stop_logged = true;
    event_t stopped = {.source = EVENT_SOURCE_CHARGE, .kind = EVENT_STOPPED, .by = (uint8_t) by,
                       .reason = (uint8_t) reason};
    events_add(&stopped);
}

/*
    ADR-009 step 2: the charge on the controller (charge_controller.c) and the auto-tuner (charge_tuner.c), kept for
    good: the weight a turn carried from throw to throw and the tuner's windows, in RAM, taken from the heap at the
    first charge (the Pico W has no static RAM to spare). The throw's room is borrowed from the heap for the throws
    that use it: with the forecast or the tuner on; with both off none is borrowed and the throw is main's loop and
    no more (the PR's review, C3). Both begin afresh at a start of the unit, at a change of powder or of the scale's
    unit, and the tuner when the profile's fine gains are changed elsewhere, the switch is turned, the target is
    changed: its windows' times are one target's (the PR's review, T2), or what the verdict passes is: the share it
    holds its gains by was counted with it (ADR-026)
*/
typedef struct {
    charge_controller_t controller;
    charge_tuner_t tuner;
} charge_step2_t;
static charge_step2_t * step2 = NULL;           // from the heap at the first charge, kept from then on
static charge_room_t * charge_room = NULL;
static int charge_tuned_profile = -1;           // the powder they are for; -1 none yet
static bool charge_tuning = false;              // the switch then
static float charge_tuned_target = NAN;         // the target the tuner's throws were thrown at
static double charge_tuned_tolerance = NAN;     // the tolerance they were counted with
static float charge_fine_part_seconds = 0.0f;   // the last throw's: from the coarse tube's stop to the throw's
static float charge_profile_kp = NAN;           // the profile's fine gains as last seen or written
static float charge_profile_kd = NAN;
static float charge_profile_ki = NAN;           // the user's alone: the tuner never moves it (the owner, 2026-11-26)
static double charge_kp = NAN;                  // the fine gains the next throw is thrown on: the tuner's, or the
static double charge_kd = NAN;                  // profile's
static double charge_kp_thrown = NAN;
static double charge_kd_thrown = NAN;
static float charge_profile_coarse_kp = NAN;    // the profile's coarse kp as last seen or written
static double charge_coarse_kp = NAN;           // the coarse kp the next throw is thrown on: the tuner's (its gains put
static double charge_coarse_kp_thrown = NAN;    // right), or the profile's
static double charge_coarse_k = 0.0;            // step 1's coarse weight a turn for the powder; 0, never measured

// What the controller costs, since the unit started
static uint32_t charge_tick_most_us = 0;
static uint32_t charge_reading_most_us = 0;
static uint64_t charge_tick_sum_us = 0;
static uint64_t charge_reading_sum_us = 0;
static uint32_t charge_tick_count = 0;
static uint32_t charge_reading_count = 0;
static size_t charge_heap_low = SIZE_MAX;

// Step 1's scale never calibrated: the defaults the simulation takes where a part was never run (step2.py). The
// verdict is read after the slowest lag and the settle time, so uncalibrated 1 s, as v1.21 (the owner, 2026-11-27)
#define CHARGE_DEFAULT_SETTLE_S 0.2f
#define CHARGE_DEFAULT_LAG_FLOW 1.0f
#define CHARGE_DEFAULT_LAG_S 0.8f


// The decimals the screen shows, by which a throw is judged (ADR-026)
static int charge_mode_decimals(void) {
    return charge_mode_config.eeprom_charge_mode_data.decimal_places == DP_3 ? 3 : 2;
}


// What the tuner counts a good throw by: the verdict's own limit
static double charge_mode_tolerance(void) {
    return charge_verdict_tolerance(charge_mode_config.eeprom_charge_mode_data.acceptance_threshold,
                                    charge_mode_decimals());
}


static void charge_step2_configure(profile_t * profile) {
    eeprom_charge_mode_data_t * data = &charge_mode_config.eeprom_charge_mode_data;
    int idx = (int) profile_get_selected_idx();
    bool same = idx == charge_tuned_profile;
    if (!same) {
        // Another powder: nothing carried holds
        charge_controller_init(&step2->controller);
        charge_tuned_profile = idx;
    }
    double tolerance = charge_mode_tolerance();
    if (!same || data->auto_tune != charge_tuning || profile->fine_kp != charge_profile_kp ||
        profile->fine_kd != charge_profile_kd || profile->fine_ki != charge_profile_ki ||
        profile->coarse_kp != charge_profile_coarse_kp ||
        charge_mode_config.target_charge_weight != charge_tuned_target || tolerance != charge_tuned_tolerance) {
        charge_tuner_init(&step2->tuner, tolerance);
        charge_tuned_tolerance = tolerance;
        charge_tuning = data->auto_tune;
        charge_tuned_target = charge_mode_config.target_charge_weight;
        charge_profile_kp = profile->fine_kp;
        charge_profile_kd = profile->fine_kd;
        charge_profile_ki = profile->fine_ki;
        charge_profile_coarse_kp = profile->coarse_kp;
        charge_kp = profile->fine_kp;
        charge_kd = profile->fine_kd;
        charge_coarse_kp = profile->coarse_kp;
        printf("Charge: the tuner begins afresh from kp %.4f, kd %.1f, ki %g, coarse kp %.4f\n",
               (double) profile->fine_kp, (double) profile->fine_kd, (double) profile->fine_ki,
               (double) profile->coarse_kp);
    }
    if (!data->auto_tune) {
        charge_kp = profile->fine_kp;
        charge_kd = profile->fine_kd;
        charge_coarse_kp = profile->coarse_kp;
    }
    charge_coarse_k = profile->coarse_weight_per_turn > 0.0f ? profile->coarse_weight_per_turn : 0.0;

    charge_config_t * config = &step2->controller.config;
    config->coarse.kp = (float) charge_coarse_kp;
    config->coarse.ki = profile->coarse_ki;
    config->coarse.kd = profile->coarse_kd;
    config->coarse.least_rps = fmaxf(get_motor_min_speed(SELECT_COARSE_TRICKLER_MOTOR), profile->coarse_min_flow_speed_rps);
    config->coarse.most_rps = fminf(get_motor_max_speed(SELECT_COARSE_TRICKLER_MOTOR), profile->coarse_max_flow_speed_rps);
    config->fine.kp = (float) charge_kp;
    config->fine.ki = profile->fine_ki;
    config->fine.kd = (float) charge_kd;
    config->fine.least_rps = fmaxf(get_motor_min_speed(SELECT_FINE_TRICKLER_MOTOR), profile->fine_min_flow_speed_rps);
    config->fine.most_rps = fminf(get_motor_max_speed(SELECT_FINE_TRICKLER_MOTOR), profile->fine_max_flow_speed_rps);
    config->coarse_threshold = data->coarse_stop_threshold;
    config->fine_threshold = data->fine_stop_threshold;
    config->backoff_enable = data->coarse_stop_backoff_enable;
    config->backoff_turns = data->coarse_stop_backoff_turns;
    config->backoff_rps = data->coarse_stop_backoff_speed_rps;
    // Step 1's records, slowest flow first, those never measured left out; none, the defaults
    const eeprom_scale_data_t * scale = scale_get_stored();
    config->settle_s = scale->settle_ms > 0.0f ? scale->settle_ms / 1000.0f : CHARGE_DEFAULT_SETTLE_S;
    config->lag_count = 0;
    for (int i = 0; i < SCALE_LAG_POINTS && config->lag_count < CHARGE_LAG_POINTS; i++) {
        if (scale->lag[i].flow_per_s > 0.0f && scale->lag[i].lag_ms > 0.0f) {
            config->lag_flow_per_s[config->lag_count] = scale->lag[i].flow_per_s;
            config->lag_s[config->lag_count] = scale->lag[i].lag_ms / 1000.0f;
            config->lag_count++;
        }
    }
    if (config->lag_count == 0) {
        config->lag_flow_per_s[0] = CHARGE_DEFAULT_LAG_FLOW;
        config->lag_s[0] = CHARGE_DEFAULT_LAG_S;
        config->lag_count = 1;
    }
    config->acceleration_rps2 = motor_get_acceleration(SELECT_FINE_TRICKLER_MOTOR);
    config->fine_weight_per_turn = profile->fine_weight_per_turn > 0.0f ? profile->fine_weight_per_turn : 0.0f;
    config->forecast = data->forecast;
    charge_kp_thrown = charge_kp;
    charge_kd_thrown = charge_kd;
    charge_coarse_kp_thrown = charge_coarse_kp;
}


// Step 1's middle lag (the median of its table), for the tuner's gains put right (step2_tuner: the same median)
static double charge_lag_middle(const charge_config_t *config) {
    double lags[CHARGE_LAG_POINTS];
    int count = config->lag_count;
    for (int i = 0; i < count; i++) {
        int j = i;
        while (j > 0 && lags[j - 1] > config->lag_s[i]) {
            lags[j] = lags[j - 1];
            j--;
        }
        lags[j] = config->lag_s[i];
    }
    return count % 2 ? lags[count / 2] : (lags[count / 2 - 1] + lags[count / 2]) / 2.0;
}


// The throw at rest, its verdict read: its own weight a turn carried, and its weight and time given to the tuner. A
// window closed, the next window's gains are the tuner's; better gains kept are written into the powder's profile and
// stored
static void charge_step2_at_rest(float reading, float target, float elapsed_s, float fine_part_s) {
    // The throw's verdict on the console, for the bench's window report (tools/charge_sim/bench/step2_windows.py)
    printf("Charge: throw %u at rest, %.3f of %.3f in %.2f s, the fine tube's part %.2f s\n",
           (unsigned) charge_throw_number, (double) reading, (double) target, (double) elapsed_s,
           (double) fine_part_s);
    charge_controller_at_rest(&step2->controller, reading);
    double carried;
    bool has_carried = charge_controller_carried(&step2->controller, &carried);
    if (has_carried) {
        printf("Charge: carried weight a turn %.4f\n", carried);
    }
    if (!charge_mode_config.eeprom_charge_mode_data.auto_tune) {
        return;
    }
    double next_kp;
    double next_kd;
    double next_coarse_kp;
    charge_tuner_step_t step = charge_tuner_throw(&step2->tuner, charge_kp_thrown, charge_kd_thrown,
                                                  charge_coarse_kp_thrown, has_carried ? carried : 0.0,
                                                  charge_coarse_k, charge_lag_middle(&step2->controller.config),
                                                  (double) reading - target, fine_part_s, &next_kp, &next_kd,
                                                  &next_coarse_kp);
    if (step == CHARGE_TUNER_THROWING) {
        return;
    }
    static const char * const said[] = {"throwing", "first window", "holding", "the kept gains again", "kept",
                                        "put back, the other way", "nothing beats the kept gains, held",
                                        "put back, the other axis", "put back as they were", "resumed"};
    printf("Tuner: %s, kp %.4f kd %.1f; next %.4f %.1f, kept %.4f %.1f\n", said[step], charge_kp_thrown,
           charge_kd_thrown, next_kp, next_kd, step2->tuner.base_kp, step2->tuner.base_kd);
    if (next_coarse_kp != charge_coarse_kp_thrown || step2->tuner.base_coarse_kp != charge_coarse_kp_thrown) {
        printf("Tuner: coarse kp %.4f; next %.4f, kept %.4f\n", charge_coarse_kp_thrown, next_coarse_kp,
               step2->tuner.base_coarse_kp);
    }
    charge_kp = next_kp;
    charge_kd = next_kd;
    charge_coarse_kp = next_coarse_kp;
    if (step != CHARGE_TUNER_KEPT) {
        return;
    }
    char path[32];
    char kp_text[16];
    char kd_text[16];
    char coarse_text[16];
    snprintf(path, sizeof(path), "powder_profiles/%d", charge_tuned_profile);
    snprintf(kp_text, sizeof(kp_text), "%.4f", step2->tuner.base_kp);
    snprintf(kd_text, sizeof(kd_text), "%.2f", step2->tuner.base_kd);
    snprintf(coarse_text, sizeof(coarse_text), "%.4f", step2->tuner.base_coarse_kp);
    const char * why = settings_write_by(path, "fine_kp", kp_text, ACTIVITY_BY_UNIT);
    why = why != NULL ? why : settings_write_by(path, "fine_kd", kd_text, ACTIVITY_BY_UNIT);
    if (why == NULL && step2->tuner.base_coarse_kp != (double) charge_profile_coarse_kp) {
        // The coarse kp the gains put right brought down: written only when it moved
        why = settings_write_by(path, "coarse_kp", coarse_text, ACTIVITY_BY_UNIT);
    }
    why = why != NULL ? why : settings_store_by(path, ACTIVITY_BY_UNIT);
    if (why != NULL) {
        printf("Tuner: kp %s kd %s not kept, %s\n", kp_text, kd_text, why);
        return;
    }
    profile_t * profile = profile_get((uint16_t) charge_tuned_profile);
    charge_profile_kp = profile != NULL ? profile->fine_kp : NAN;
    charge_profile_kd = profile != NULL ? profile->fine_kd : NAN;
    charge_profile_ki = profile != NULL ? profile->fine_ki : NAN;
    charge_profile_coarse_kp = profile != NULL ? profile->coarse_kp : NAN;
}


static void charge_cost_add(uint32_t us, uint32_t * most, uint64_t * sum, uint32_t * count) {
    *most = us > *most ? us : *most;
    *sum += us;
    *count += 1;
}


void charge_mode_get_cost(charge_cost_t * cost) {
    cost->tick_most_us = charge_tick_most_us;
    cost->tick_mean_us = charge_tick_count ? (uint32_t) (charge_tick_sum_us / charge_tick_count) : 0;
    cost->reading_most_us = charge_reading_most_us;
    cost->reading_mean_us = charge_reading_count ? (uint32_t) (charge_reading_sum_us / charge_reading_count) : 0;
    cost->heap_low = charge_heap_low == SIZE_MAX ? 0 : (uint32_t) charge_heap_low;
    cost->fit_late = step2 != NULL ? step2->controller.fit_late : 0;
}




// Definitions
typedef enum {
    CHARGE_MODE_EVENT_NO_EVENT = (1 << 0),
    CHARGE_MODE_EVENT_UNDER_CHARGE = (1 << 1),
    CHARGE_MODE_EVENT_OVER_CHARGE = (1 << 2),
} ChargeModeEventBit_t;


static bool charge_mode_end_on_motor_fault(void);


// The charge's status on the LEDs, and on the display's backlight where the person has it follow them (ADR-025); else
// the backlight keeps its own colour
static void charge_mode_show_status(rgbw_u32_t colour) {
    bool follows = charge_mode_config.eeprom_charge_mode_data.backlight_follows_status;
    neopixel_led_set_colour(follows ? colour : neopixel_led_default_colours()->mini12864_backlight_colour,
                            colour, colour, true);
}


void charge_mode_wait_for_zero() {
    // Set colour to not ready
    charge_mode_show_status(charge_mode_config.eeprom_charge_mode_data.neopixel_not_ready_colour);
    
    // Wait for 10 measurements and wait for stable
    float readings[10];
    float_ring_t data_buffer;
    float_ring_init(&data_buffer, readings, 10);

    // Update current status
    snprintf(title_string, sizeof(title_string), "Waiting for Zero");

    // A zero asked, at the unit or over the API, starts the count of steady readings again: none from before it, or
    // from before it lands, makes the zero this throw pours from (ADR-003, gate 4)
    uint32_t zero_count = scale_get_zero_count();
    uint8_t readings_since_zero = 0;

    // Stop condition: 10 stable measurements 300 ms apart (3 seconds at least)
    while (true) {
        TickType_t last_measurement_tick = xTaskGetTickCount();

        // A stop asked; a zero is asked by the screen itself (scale_ask_zero(), ADR-010, gate 2)
        if (charge_mode_stop_asked()) {
            charge_mode_config.charge_mode_state = CHARGE_MODE_EXIT;
            return;
        }

        if (charge_mode_end_on_motor_fault()) {
            return;
        }

        // Perform measurement (waited for up to 300 ms)
        float current_measurement;
        if (scale_block_wait_for_next_measurement(300, &current_measurement)){
            float_ring_add(&data_buffer, current_measurement);
            if (readings_since_zero < UINT8_MAX) {
                readings_since_zero += 1;
            }
        }
        if (scale_get_zero_count() != zero_count) {
            zero_count = scale_get_zero_count();
            readings_since_zero = 0;
        }

        // Generate stop condition
        if (float_ring_count(&data_buffer) >= 10 && readings_since_zero >= 10) {
            if (float_ring_sd(&data_buffer) < charge_mode_config.eeprom_charge_mode_data.set_point_sd_margin &&
                fabsf(float_ring_mean(&data_buffer)) < charge_mode_config.eeprom_charge_mode_data.set_point_mean_margin) {
                // Into pouring under the lock the API's zero takes, and only with no zero asked since: a zero
                // asked over the API is refused from here on (charging)
                activity_lock();
                bool zero_since = scale_get_zero_count() != zero_count;
                if (!zero_since) {
                    charge_mode_config.charge_mode_state = CHARGE_MODE_WAIT_FOR_COMPLETE;
                }
                activity_unlock();
                if (!zero_since) {
                    return;
                }
                zero_count = scale_get_zero_count();
                readings_since_zero = 0;
            }
        }

        // Wait for minimum 300 ms (but can skip if previously wait already)
        vTaskDelayUntil(&last_measurement_tick, pdMS_TO_TICKS(300));
    }
}

// A missing reading during a charge (ADR-013), judged by the scale's own rhythm, so a slow scale is not a failed one
#define CHARGE_STALE_INTERVALS 3                // no reading for this many usual intervals: the tricklers pause
#define CHARGE_LOST_INTERVALS 10                // this many, and
#define CHARGE_LOST_MIN_MS 1000                 // never under this: the scale is lost
#define CHARGE_USUAL_INTERVAL_UNKNOWN_MS 250    // the rhythm not known yet: take a slow scale's, a G&G's
#define CHARGE_PAUSES_BORNE 2                   // a third pause in one throw ends it
#define CHARGE_STEADY_READINGS 10               // steady after a pause: the zero test less its zero
#define CHARGE_STEADY_SPACING_MS 300
#define CHARGE_STEADY_LIMIT_MS (2 * CHARGE_STEADY_READINGS * CHARGE_STEADY_SPACING_MS)  // not steady by then: unsteady

typedef enum {
    CHARGE_PAUSE_RESUMED = 0,
    CHARGE_PAUSE_EXIT,          // the reset button, or the console's charge stop
    CHARGE_PAUSE_LOST,
    CHARGE_PAUSE_UNSTEADY,
    CHARGE_PAUSE_UNRELIABLE,
} charge_pause_result_t;


/*
    A pause (ADR-013): both tricklers to 0, then wait until readings are back and steady, as the zero test judges
    them less its zero: ten readings 300 ms apart, their spread under set_point_sd_margin. The settled weight is
    given back for the charge to decide from. A pause cannot take back powder already poured, so the charge never
    goes on from the first reading back.
*/
static charge_pause_result_t charge_mode_pause(uint8_t pause_count, uint32_t lost_ms, TickType_t * last_reading_tick,
                                               float * settled_weight) {
    motor_set_speed(SELECT_FINE_TRICKLER_MOTOR, 0);
    motor_set_speed(SELECT_COARSE_TRICKLER_MOTOR, 0);

    if (pause_count > CHARGE_PAUSES_BORNE) {
        printf("Charge: pause %u, more than %u in one throw\n", pause_count, CHARGE_PAUSES_BORNE);
        return CHARGE_PAUSE_UNRELIABLE;
    }
    printf("Charge: paused, no reading for %lu ms (pause %u)\n",
           (unsigned long) ((xTaskGetTickCount() - *last_reading_tick) * portTICK_PERIOD_MS), pause_count);
    snprintf(title_string, sizeof(title_string), "Paused: no reading");
    charge_paused = true;
    event_t paused = {.source = EVENT_SOURCE_THROW, .kind = EVENT_PAUSED, .throw_number = charge_throw_number,
                      .number = pause_count};
    events_add(&paused);

    float readings[CHARGE_STEADY_READINGS];
    float_ring_t steady_buffer;
    float_ring_init(&steady_buffer, readings, CHARGE_STEADY_READINGS);
    bool readings_back = false;
    TickType_t back_tick = 0;

    while (true) {
        TickType_t loop_tick = xTaskGetTickCount();

        if (charge_mode_stop_asked()) {
            return CHARGE_PAUSE_EXIT;
        }

        float weight;
        if (scale_block_wait_for_next_measurement(CHARGE_STEADY_SPACING_MS, &weight)) {
            *last_reading_tick = xTaskGetTickCount();
            if (!readings_back) {
                readings_back = true;
                back_tick = *last_reading_tick;
            }
            float_ring_add(&steady_buffer, weight);
            if (float_ring_count(&steady_buffer) >= CHARGE_STEADY_READINGS &&
                float_ring_sd(&steady_buffer) < charge_mode_config.eeprom_charge_mode_data.set_point_sd_margin) {
                *settled_weight = float_ring_mean(&steady_buffer);
                printf("Charge: resumed from a settled %.3f\n", *settled_weight);
                charge_paused = false;
                event_t resumed = {.source = EVENT_SOURCE_THROW, .kind = EVENT_RESUMED,
                                   .throw_number = charge_throw_number, .value = *settled_weight};
                events_add(&resumed);
                return CHARGE_PAUSE_RESUMED;
            }
        }

        TickType_t now = xTaskGetTickCount();
        if ((now - *last_reading_tick) * portTICK_PERIOD_MS >= lost_ms) {
            return CHARGE_PAUSE_LOST;
        }
        if (readings_back && (now - back_tick) * portTICK_PERIOD_MS >= CHARGE_STEADY_LIMIT_MS) {
            return CHARGE_PAUSE_UNSTEADY;
        }

        vTaskDelayUntil(&loop_tick, pdMS_TO_TICKS(CHARGE_STEADY_SPACING_MS));
    }
}


/*
    The scale failed during a charge (ADR-013), or a motor driver did (ADR-012): the tricklers stay stopped, the gate
    closes, the screen says why, and a press of a button, or a stop asked by the API or the console, goes back to the
    menu. Until then the charge is in `fault` (ADR-003, gate 4): the throw that ran ended, and the charge logged
    stopped by the unit, at the fault; its acknowledgment is no event.
*/
static void charge_mode_scale_fault(const char * reason, event_reason_t throw_reason, uint8_t motor,
                                    const char * fault) {
    motor_set_speed(SELECT_FINE_TRICKLER_MOTOR, 0);
    motor_set_speed(SELECT_COARSE_TRICKLER_MOTOR, 0);

    if (gate_enabled()) {
        gate_set_ratio(GATE_RATIO_CLOSED, true);
    }

    charge_mode_show_status(charge_mode_config.eeprom_charge_mode_data.neopixel_not_ready_colour);
    // A throw that was running is over: its timer stops, as at a normal end, and the screen shows the time it ran.
    // Outside a throw the screen keeps the time of the last one
    charge_mode_pour_ended();
    charge_ended_on_fault = true;
    snprintf(title_string, sizeof(title_string), "%s", reason);
    printf("Charge: ended, %s\n", reason);
    charge_mode_throw_ended(throw_reason, motor, fault);
    charge_mode_log_stopped(ACTIVITY_BY_UNIT, EVENT_REASON_FAULT);

    // Until acknowledged: a stop, which the screen sends for any press at the unit (ADR-010, gate 2)
    while (!activity_take_stop(NULL)) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    charge_mode_config.charge_mode_state = CHARGE_MODE_EXIT;
}


// A motor driver that reports a fault, or no longer answers, ends the charge in any of its states (ADR-012: in a
// throw since step 4; waiting for zero and for the cup since step 6). True when it ended the charge
static bool charge_mode_end_on_motor_fault(void) {
    const char * motor_fault = motors_get_fault();
    if (motor_fault == NULL) {
        return false;
    }
    // Which driver, and its state in the API's words (ok, absent, short, hot, reset, supply)
    const char * coarse = motor_driver_get_status_string(SELECT_COARSE_TRICKLER_MOTOR);
    bool coarse_faulted = coarse != NULL && strcmp(coarse, "ok") != 0;
    const char * status = coarse_faulted ? coarse : motor_driver_get_status_string(SELECT_FINE_TRICKLER_MOTOR);
    charge_mode_scale_fault(motor_fault, EVENT_REASON_DRIVER_FAULT, coarse_faulted ? 0 : 1, status);
    return true;
}


/*
    The wait before the verdict: the slowest lag and the settle time after the stop (ADR-009 step 2), so what was poured
    has landed and shows. A stop and a driver's fault are read through it, as while the throw pours. False when either
    ended the throw, with no verdict (ADR-025)
*/
#define CHARGE_SETTLE_LOOK_MS 20

static bool charge_mode_wait_to_settle(void) {
    const TickType_t began = xTaskGetTickCount();
    const TickType_t wait =
        pdMS_TO_TICKS((uint32_t) (charge_controller_verdict_after_s(&step2->controller) * 1000.0));
    while (true) {
        if (charge_mode_stop_asked()) {
            charge_mode_config.charge_mode_state = CHARGE_MODE_EXIT;
            return false;
        }
        if (charge_mode_end_on_motor_fault()) {
            return false;
        }
        TickType_t waited = xTaskGetTickCount() - began;
        if (waited >= wait) {
            return true;
        }
        TickType_t left = wait - waited;
        vTaskDelay(left < pdMS_TO_TICKS(CHARGE_SETTLE_LOOK_MS) ? left : pdMS_TO_TICKS(CHARGE_SETTLE_LOOK_MS));
    }
}


/*
    The throw judged, and only then the cup asked for (ADR-025): the result is kept and its record closed, the throw
    ends, and the state goes to the cup's removal, so whoever reads "lift the cup" finds this throw's result with it.
    The event comes after them: a client it wakes reads all of them
*/
static void charge_mode_give_verdict(void) {
    const eeprom_charge_mode_data_t * data = &charge_mode_config.eeprom_charge_mode_data;
    float current_measurement = scale_get_current_measurement();
    // As the screen shows it, within the acceptance threshold (ADR-026)
    charge_verdict_t verdict = charge_verdict(charge_mode_config.target_charge_weight, current_measurement,
                                              data->acceptance_threshold, charge_mode_decimals());
    event_result_t result;

    // Over charged
    if (verdict == CHARGE_VERDICT_OVER) {
        result = EVENT_RESULT_OVER;
        charge_mode_show_status(data->neopixel_over_charge_colour);
        charge_mode_config.charge_mode_event |= CHARGE_MODE_EVENT_OVER_CHARGE;
    }
    // Under charged
    else if (verdict == CHARGE_VERDICT_UNDER) {
        result = EVENT_RESULT_UNDER;
        charge_mode_show_status(data->neopixel_under_charge_colour);
        charge_mode_config.charge_mode_event |= CHARGE_MODE_EVENT_UNDER_CHARGE;
    }
    // Normal
    else {
        result = EVENT_RESULT_GOOD;
        charge_mode_show_status(data->neopixel_normal_charge_colour);
        charge_mode_config.charge_mode_event &= ~(CHARGE_MODE_EVENT_UNDER_CHARGE | CHARGE_MODE_EVENT_OVER_CHARGE);
    }

    charge_last_throw = charge_throw_number;
    charge_last_simulated = charge_throw_simulated;
    charge_last_result = result;
    charge_last_reason = EVENT_REASON_FINISHED;
    charge_last_weight = current_measurement;
    // The record before the event, so a client the event wakes reads the throw it names (ADR-016, gate 1)
    charge_throws_close((uint8_t) result, (uint8_t) EVENT_REASON_FINISHED, current_measurement);
    // The throw is finished: what it read may be written again (ADR-003, gates 3 and 4)
    activity_throw_end();
    charge_mode_config.charge_mode_state = CHARGE_MODE_WAIT_FOR_CUP_REMOVAL;
    event_t finished = {.source = EVENT_SOURCE_THROW, .kind = EVENT_FINISHED, .throw_number = charge_throw_number,
                        .result = (uint8_t) result, .value = current_measurement,
                        .value2 = last_charge_elapsed_seconds};
    events_add(&finished);
    // Out of the throw, so gains kept are written as any setting between throws
    charge_step2_at_rest(current_measurement, charge_mode_config.target_charge_weight, last_charge_elapsed_seconds,
                         charge_fine_part_seconds);
}


void charge_mode_wait_for_complete() {

    charge_start_tick = xTaskGetTickCount();
    charge_timer_running = true;

    // Set colour to under charge
    charge_mode_show_status(charge_mode_config.eeprom_charge_mode_data.neopixel_under_charge_colour);

    // If the servo gate is used then it has to be opened
    if (gate_enabled()) {
        gate_set_ratio(GATE_RATIO_OPEN, false);
    }
    // Update current status
    char target_weight_string[WEIGHT_STRING_LEN];
    float_to_string(target_weight_string, charge_mode_config.target_charge_weight, charge_mode_config.eeprom_charge_mode_data.decimal_places);

    snprintf(title_string, sizeof(title_string),
             "Target: %s",
             target_weight_string);

    // ADR-009 step 2: the throw on the controller, given its config from the profile, the charge settings and step 1's
    // records, a tick each millisecond and each reading as it comes; it sets both tubes' speeds
    charge_controller_t * controller = &step2->controller;
    profile_t * profile = profile_get_selected();
    charge_step2_configure(profile);
    // The record: what the throw is thrown on (ADR-016, gate 1)
    charge_throw_t * record = charge_throws_current();
    if (record != NULL) {
        const charge_config_t * config = &controller->config;
        const eeprom_charge_mode_data_t * data = &charge_mode_config.eeprom_charge_mode_data;
        record->configured = 1;
        record->coarse_kp = config->coarse.kp;
        record->coarse_ki = config->coarse.ki;
        record->coarse_kd = config->coarse.kd;
        record->fine_kp = config->fine.kp;
        record->fine_ki = config->fine.ki;
        record->fine_kd = config->fine.kd;
        record->by_tuner = data->auto_tune && (config->fine.kp != profile->fine_kp ||
                                               config->fine.kd != profile->fine_kd ||
                                               config->coarse.kp != profile->coarse_kp);
        record->coarse_threshold = config->coarse_threshold;
        record->fine_threshold = config->fine_threshold;
        record->acceptance_threshold = data->acceptance_threshold;
        record->forecast = config->forecast;
        record->auto_tune = data->auto_tune;
        record->backoff = config->backoff_enable;
    }
    // The throw's room, for the forecast and for the tuner (the weight a turn it learns): borrowed at the first throw
    // that uses it and kept until the charge ends; with both switches off none is borrowed
    bool room_used = charge_mode_config.eeprom_charge_mode_data.forecast ||
                     charge_mode_config.eeprom_charge_mode_data.auto_tune;
    if (room_used && charge_room == NULL) {
        charge_room = (charge_room_t *) pvPortMalloc(sizeof(charge_room_t));
        if (charge_room == NULL) {
            printf("Charge: no room for the throw, %u bytes\n", (unsigned) sizeof(charge_room_t));
        }
    }
    if ((room_used && charge_room == NULL) ||
        !charge_controller_start(controller, room_used ? charge_room : NULL, charge_mode_config.target_charge_weight,
                                 (double) chip_time_us() / 1000.0)) {
        charge_mode_scale_fault("No memory", EVENT_REASON_FAULT, 0, NULL);
        return;
    }
    double carried;
    bool has_carried = charge_controller_carried(controller, &carried);
    printf("Charge: throw %u on fine kp %.4f kd %.1f, weight a turn %s%.4f\n", (unsigned) charge_throw_number,
           (double) controller->config.fine.kp, (double) controller->config.fine.kd,
           has_carried ? "carried " : "its own, none yet ", has_carried ? carried : 0.0);

    // A missing reading pauses the tricklers, and a lost scale ends the charge, by the scale's own rhythm (ADR-013)
    uint32_t usual_interval_ms = scale_get_usual_interval_ms();
    if (usual_interval_ms == 0) {
        usual_interval_ms = CHARGE_USUAL_INTERVAL_UNKNOWN_MS;
    }
    const uint32_t stale_ms = CHARGE_STALE_INTERVALS * usual_interval_ms;
    uint32_t lost_ms = CHARGE_LOST_INTERVALS * usual_interval_ms;
    if (lost_ms < CHARGE_LOST_MIN_MS) {
        lost_ms = CHARGE_LOST_MIN_MS;
    }
    uint8_t pause_count = 0;
    TickType_t last_reading_tick = xTaskGetTickCount();
    printf("Charge: the scale's usual interval %lu ms; a pause after %lu ms without a reading, lost after %lu ms\n",
           (unsigned long) usual_interval_ms, (unsigned long) stale_ms, (unsigned long) lost_ms);

    bool coarse_moved = true;
    TickType_t coarse_stop_tick = 0;
    double coarse_set = 0.0;
    double fine_set = 0.0;
    float last_reading = NAN;   // for the record's stops
    TickType_t wake = xTaskGetTickCount();
    while (true) {
        // The loop's own millisecond; a turn that ran past it still blocks a tick, so the tasks below it always get
        // time (ADR-018, gate 2)
        if (xTaskDelayUntil(&wake, pdMS_TO_TICKS(1)) == pdFALSE) {
            vTaskDelay(1);
            wake = xTaskGetTickCount();
        }
        if (charge_mode_stop_asked()) {
            motor_set_speed(SELECT_FINE_TRICKLER_MOTOR, 0);
            motor_set_speed(SELECT_COARSE_TRICKLER_MOTOR, 0);
            charge_mode_pour_ended();
            charge_mode_config.charge_mode_state = CHARGE_MODE_EXIT;
            return;
        }
        // A motor driver that reports a fault, or no longer answers, ends the throw as a failed scale does (ADR-012)
        if (charge_mode_end_on_motor_fault()) {
            return;
        }

        uint32_t began_us = (uint32_t) chip_time_us();
        charge_controller_tick(controller, (double) chip_time_us() / 1000.0);
        charge_cost_add((uint32_t) chip_time_us() - began_us, &charge_tick_most_us, &charge_tick_sum_us, &charge_tick_count);

        float current_weight;
        if (scale_take_new_measurement(&current_weight)) {
            last_reading_tick = xTaskGetTickCount();
            last_reading = current_weight;
            began_us = (uint32_t) chip_time_us();
            charge_controller_reading(controller, (double) chip_time_us() / 1000.0, current_weight);
            charge_cost_add((uint32_t) chip_time_us() - began_us, &charge_reading_most_us, &charge_reading_sum_us,
                            &charge_reading_count);
            size_t heap_free = xPortGetFreeHeapSize();
            charge_heap_low = heap_free < charge_heap_low ? heap_free : charge_heap_low;
        }
        else if ((xTaskGetTickCount() - last_reading_tick) * portTICK_PERIOD_MS >= stale_ms) {
            pause_count += 1;
            if (record != NULL) {
                record->pauses = pause_count;
            }
            charge_pause_result_t pause = charge_mode_pause(pause_count, lost_ms, &last_reading_tick, &current_weight);
            if (pause == CHARGE_PAUSE_EXIT) {
                charge_mode_pour_ended();
                charge_mode_config.charge_mode_state = CHARGE_MODE_EXIT;
                return;
            }
            if (pause != CHARGE_PAUSE_RESUMED) {
                charge_mode_scale_fault(pause == CHARGE_PAUSE_LOST ? "Scale: no reading" :
                                        pause == CHARGE_PAUSE_UNSTEADY ? "Scale: unsteady" : "Scale: unreliable",
                                        pause == CHARGE_PAUSE_LOST ? EVENT_REASON_SCALE_NO_READING :
                                        pause == CHARGE_PAUSE_UNSTEADY ? EVENT_REASON_SCALE_UNSTEADY :
                                        EVENT_REASON_SCALE_UNRELIABLE, 0, NULL);
                return;
            }
            snprintf(title_string, sizeof(title_string), "Target: %s", target_weight_string);
            // Both motors stood through the pause: counted from standing, and given the settled weight at once
            double now_ms = (double) chip_time_us() / 1000.0;
            charge_controller_resume(controller, now_ms);
            charge_controller_reading(controller, now_ms, current_weight);
            last_reading = current_weight;
            coarse_set = 0.0;
            fine_set = 0.0;
            wake = xTaskGetTickCount();
        }

        // The speeds asked, set as they change; those before, for the record's stops
        double coarse_was = coarse_set;
        double fine_was = fine_set;
        if (controller->coarse_rps != coarse_set) {
            coarse_set = controller->coarse_rps;
            motor_set_speed(SELECT_COARSE_TRICKLER_MOTOR, (float) coarse_set);
        }
        if (controller->fine_rps != fine_set) {
            fine_set = controller->fine_rps;
            motor_set_speed(SELECT_FINE_TRICKLER_MOTOR, (float) fine_set);
        }
        // The coarse tube stopped for good: the servo gate to its ratio (0.0 open, 1.0 closed), as today
        if (coarse_moved && !controller->coarse_moves) {
            coarse_moved = false;
            coarse_stop_tick = xTaskGetTickCount();
            // Not moved when the ratio is not set (null, held as -1): sent, -1 was the gate's "disabled" and left it so
            float stop_ratio = charge_mode_config.eeprom_charge_mode_data.coarse_stop_gate_ratio;
            if (gate_enabled() && stop_ratio >= 0.0f) {
                gate_set_ratio(stop_ratio, false);
            }
            if (record != NULL) {
                record->coarse_s = (float) ((coarse_stop_tick - charge_start_tick) * portTICK_PERIOD_MS) / 1000.0f;
                record->coarse_stop_weight = last_reading;
                record->coarse_stop_rps = (float) coarse_was;
            }
        }
        if (controller->done) {
            if (record != NULL) {
                record->fine_stop_weight = last_reading;
                record->fine_stop_rps = (float) fine_was;
                if (!coarse_moved) {
                    record->fine_s = (float) ((xTaskGetTickCount() - coarse_stop_tick) * portTICK_PERIOD_MS) / 1000.0f;
                }
            }
            motor_set_speed(SELECT_FINE_TRICKLER_MOTOR, 0);
            motor_set_speed(SELECT_COARSE_TRICKLER_MOTOR, 0);
            break;
        }
    }

    // The fine tube turned and the reading did not rise (an empty hopper): the charge ends on a fault, as a lost
    // scale's does, and waits to be acknowledged (ADR-009, 2026-11-26)
    if (controller->starved) {
        charge_mode_scale_fault("Fine: no powder", EVENT_REASON_FAULT, 0, NULL);
        return;
    }

    // Stop the timer
    TickType_t now = xTaskGetTickCount();
    TickType_t elapsed_ticks = now - charge_start_tick;
    last_charge_elapsed_seconds = (float)(elapsed_ticks * portTICK_PERIOD_MS) / 1000.0f;
    // The fine tube's part, from the coarse tube's stop: what the tuner times, as it does not grow with the charge
    // (the PR's review, T1); 0 for a throw that ended before the coarse tube stopped
    charge_fine_part_seconds = coarse_moved ? 0.0f : (float) ((now - coarse_stop_tick) * portTICK_PERIOD_MS) / 1000.0f;
    if (record != NULL) {
        record->elapsed_s = last_charge_elapsed_seconds;
    }
    charge_timer_running = false;

    // Close the gate if the servo gate is present
    if (gate_enabled()) {
        gate_set_ratio(GATE_RATIO_CLOSED, true);
    }
    TickType_t closed_tick = xTaskGetTickCount();

    // Precharge
    if (charge_mode_config.eeprom_charge_mode_data.precharge_enable &&
    gate_enabled()) {
        // The gate's close returns when its command ends, not when the servo arrives: the person's wait lets it get
        // there before powder comes behind it (ADR-022)
        vTaskDelay(pdMS_TO_TICKS(charge_mode_config.eeprom_charge_mode_data.precharge_delay_ms));
        printf("Charge: precharge after %lu ms\n",
               (unsigned long) ((xTaskGetTickCount() - closed_tick) * portTICK_PERIOD_MS));

        // Start the pre-charge
        motor_set_speed(SELECT_COARSE_TRICKLER_MOTOR, charge_mode_config.eeprom_charge_mode_data.precharge_speed_rps);
        vTaskDelay(pdMS_TO_TICKS(charge_mode_config.eeprom_charge_mode_data.precharge_time_ms));

        motor_set_speed(SELECT_COARSE_TRICKLER_MOTOR, 0);
    }
    else {
        vTaskDelay(pdMS_TO_TICKS(20));  // Wait for other tasks to complete
    }

    // Still charging until the throw is judged: the cup is asked for after its verdict (ADR-025)
    if (charge_mode_wait_to_settle()) {
        charge_mode_give_verdict();
    }
}


/*
    How far below zero the reading goes before the cup counts as lifted: CHARGE_CUP_LIFT_MARGINS of the zero margin,
    which the scale's calibration sets from the scale's own step (ADR-009, 2026-11-26). A finished charge reads
    positive, so a steady reading that far below zero is the cup off, whatever the cup weighs and whatever the unit. A
    fixed 10 assumed grains (a cup under 10 g on a scale in grams was never seen lifted); half the cup's weight, tried
    first, waited for ever with a cup lighter than the one weighed, or a unit changed since (the review's S2)
*/
#define CHARGE_CUP_LIFT_MARGINS 10.0f
static float charge_mode_cup_lift(void) {
    return CHARGE_CUP_LIFT_MARGINS * charge_mode_config.eeprom_charge_mode_data.set_point_mean_margin;
}


void charge_mode_wait_for_cup_removal() {
    // Update current status
    snprintf(title_string, sizeof(title_string), "Remove Cup");

    float readings[5];
    float_ring_t data_buffer;
    float_ring_init(&data_buffer, readings, 5);

    // Stop condition: 5 stable measurements in 300ms apart (1.5 seconds minimum)
    while (true) {
        TickType_t last_sample_tick = xTaskGetTickCount();

        if (charge_mode_stop_asked()) {
            charge_mode_config.charge_mode_state = CHARGE_MODE_EXIT;
            return;
        }

        if (charge_mode_end_on_motor_fault()) {
            return;
        }

        // Perform measurement
        float current_weight;
        if (!scale_block_wait_for_next_measurement(200, &current_weight)) {
            // If no measurement within 200ms then poll the button and retry
            continue;
        }
        float_ring_add(&data_buffer, current_weight);

        // Generate stop condition
        if (float_ring_count(&data_buffer) >= 5) {
            if (float_ring_sd(&data_buffer) < charge_mode_config.eeprom_charge_mode_data.set_point_sd_margin &&
                float_ring_mean(&data_buffer) < -charge_mode_cup_lift()){
                break;
            }
        }

        // Wait for next measurement
        vTaskDelayUntil(&last_sample_tick, pdMS_TO_TICKS(300));
    }

    // Reset LED to default colour
    neopixel_led_set_colour(neopixel_led_default_colours()->mini12864_backlight_colour,
                            neopixel_led_default_colours()->led1_colour,
                            neopixel_led_default_colours()->led2_colour,
                            true);

    charge_mode_config.charge_mode_state = CHARGE_MODE_WAIT_FOR_CUP_RETURN;
}

void charge_mode_wait_for_cup_return() { 
    // Set colour to not ready
    charge_mode_show_status(charge_mode_config.eeprom_charge_mode_data.neopixel_not_ready_colour);

    snprintf(title_string, sizeof(title_string), "Return Cup");

    while (true) {
        TickType_t last_sample_tick = xTaskGetTickCount();

        // A stop asked; a zero is asked by the screen itself (scale_ask_zero(), ADR-010, gate 2)
        if (charge_mode_stop_asked()) {
            charge_mode_config.charge_mode_state = CHARGE_MODE_EXIT;
            return;
        }

        if (charge_mode_end_on_motor_fault()) {
            return;
        }

        // Perform measurement
        float current_weight;
        if (!scale_block_wait_for_next_measurement(200, &current_weight)) {
            // If no measurement within 200ms then poll the button and retry
            continue;
        }

        if (current_weight >= 0) {
            break;
        }

        // Wait for next measurement
        vTaskDelayUntil(&last_sample_tick, pdMS_TO_TICKS(20));
    }

    charge_mode_config.charge_mode_state = CHARGE_MODE_WAIT_FOR_ZERO;
}


// The charge's state in its own words, as the screen shows it (ADR-010, gate 4: the screen draws, the charge does not)
const char *charge_mode_get_title(void) {
    return title_string;
}


/*
    What the charge keeps for good: the controller and the tuner (ADR-009, gate 3) and the throws' record (ADR-016,
    gate 1), from the heap. Taken at the start, when the heap is whole, and by a charge that finds them missing. Taken
    at the first charge they could land above another's blocks (a fetch's, in flight) and stay there, the heap split
    around them: no throw's room, some 30 KB in one piece, fitted again until a restart (the review of 2026-12-04, C1).
    False, and said, when there was no room
*/
static bool charge_mode_take_kept(void) {
    if (step2 == NULL) {
        step2 = (charge_step2_t *) pvPortMalloc(sizeof(charge_step2_t));
        if (step2 == NULL) {
            printf("Charge: no room for the controller, %u bytes\n", (unsigned) sizeof(charge_step2_t));
            return false;
        }
        charge_controller_init(&step2->controller);
        charge_tuner_init(&step2->tuner, charge_mode_tolerance());
        charge_tuned_profile = -1;
    }
    if (!charge_throws_ready()) {
        printf("Charge: no room for the throws' record\n");
        return false;
    }
    return true;
}


uint8_t charge_mode_menu(void) {
    // No charge with a motor driver not OK, from the menu or the web (ADR-012): the fault screen, before this mode
    // draws anything (step 6). motors_ready() sets up again each driver not OK, so a passing fault does not refuse
    if (!motors_ready()) {
        printf("Charge: not started, %s\n", motors_get_fault());
        charge_mode_config.charge_mode_state = CHARGE_MODE_EXIT;
        return JOBS_EXIT_MOTOR_FAULT;   // the screen shows the fault (ADR-010, gate 2: a job draws nothing of it)
    }

    // A new charge: no fault of the last one on its screen
    charge_ended_on_fault = false;

    // The charge is the unit's job until it ends (ADR-003, gate 3): the motors' settings are refused meanwhile. Its
    // start is logged with who asked (gate 4)
    // One target for the unit: the chosen charge profile's (ADR-014). Read as the job begins, under the lock it is
    // written under (review D2); each throw takes its own as it begins
    activity_lock();
    charge_mode_config.target_charge_weight = charge_mode_get_target();
    uint8_t charge_profile = charge_profiles_chosen();
    uint8_t powder_profile = (uint8_t) profile_get_selected_idx();
    activity_job_begin(ACTIVITY_CHARGE);
    activity_unlock();
    charge_end_by = ACTIVITY_BY_BUTTON;
    charge_stop_logged = false;
    event_t started = {.source = EVENT_SOURCE_CHARGE, .kind = EVENT_STARTED, .by = (uint8_t) activity_job_by(),
                       .number = powder_profile, .result = charge_profile,
                       .value = charge_mode_config.target_charge_weight};
    events_add(&started);

    // Enable motor on entering the charge mode
    motor_enable(SELECT_COARSE_TRICKLER_MOTOR, true);
    motor_enable(SELECT_FINE_TRICKLER_MOTOR, true);

    charge_mode_config.charge_mode_state = CHARGE_MODE_WAIT_FOR_ZERO;

    // The controller, the tuner and the throws' record, kept from the start; none to have, the charge ends at once and
    // says why. A throw's room is borrowed by the first throw that uses it (charge_mode_wait_for_complete)
    if (!charge_mode_take_kept()) {
        charge_mode_scale_fault("No memory", EVENT_REASON_FAULT, 0, NULL);
    }

    bool quit = false;
    while (quit == false) {
        switch (charge_mode_config.charge_mode_state) {
            case CHARGE_MODE_WAIT_FOR_ZERO: {
                // A throw from its zeroing to its verdict: what it reads is not written meanwhile (gate 3). Its
                // target and powder are the chosen charge profile's as it begins (ADR-014), taken under the lock they
                // are written under. Each is numbered and logged (gate 4)
                activity_lock();
                float throw_target = charge_mode_get_target();
                uint8_t throw_charge_profile = charge_profiles_chosen();
                uint8_t throw_powder_profile = (uint8_t) profile_get_selected_idx();
                bool has_target = charge_mode_target_fits(throw_target);
                if (has_target) {
                    charge_mode_config.target_charge_weight = throw_target;
                    activity_throw_begin();
                }
                activity_unlock();
                if (!has_target) {
                    // Another charge profile chosen between throws, its target not set: the unit never throws a
                    // weight nobody set
                    charge_mode_scale_fault("No target", EVENT_REASON_FAULT, 0, NULL);
                    break;
                }
                charge_throw_number += 1;
                charge_paused = false;
                // The time is this throw's from its start: none until it pours, never the last one's (ADR-024: an
                // agent read a finished throw's time beside a stopped one)
                last_charge_elapsed_seconds = NAN;
                charge_throw_simulated = scale_simulation_is_on() ||
                                         scale_get_running_driver() == SCALE_DRIVER_SIMULATED;
                charge_throws_open(charge_throw_number, throw_charge_profile, throw_powder_profile,
                                   charge_mode_config.target_charge_weight, charge_throw_simulated);
                event_t throw_started = {.source = EVENT_SOURCE_THROW, .kind = EVENT_STARTED,
                                         .throw_number = charge_throw_number,
                                         .number = throw_powder_profile, .result = throw_charge_profile,
                                         .value = charge_mode_config.target_charge_weight};
                events_add(&throw_started);
                charge_mode_wait_for_zero();
                break;
            }
            case CHARGE_MODE_WAIT_FOR_COMPLETE:
                charge_mode_wait_for_complete();
                break;
            case CHARGE_MODE_WAIT_FOR_CUP_REMOVAL:
                charge_mode_wait_for_cup_removal();
                break;
            case CHARGE_MODE_WAIT_FOR_CUP_RETURN:
                charge_mode_wait_for_cup_return();
                break;
            case CHARGE_MODE_EXIT:
            default:
                quit = true;
                break;
        }
    }

    // Reset LED to default colour
    neopixel_led_set_colour(neopixel_led_default_colours()->mini12864_backlight_colour,
                            neopixel_led_default_colours()->led1_colour,
                            neopixel_led_default_colours()->led2_colour,
                            true);

    // Diable motors on exiting the mode
    motor_enable(SELECT_COARSE_TRICKLER_MOTOR, false);
    motor_enable(SELECT_FINE_TRICKLER_MOTOR, false);
    if (charge_room != NULL) {
        vPortFree(charge_room);
        charge_room = NULL;
    }

    // The job is over, a throw cut short with it (ADR-003, gates 3 and 4): logged, unless a fault logged it
    charge_mode_throw_ended(EVENT_REASON_STOPPED, 0, NULL);
    charge_mode_log_stopped(charge_end_by, EVENT_REASON_STOPPED);
    activity_job_end();

    return 1;  // return back to main menu
}


bool charge_mode_config_init(void) {
    // Read charge mode config from EEPROM: whatever is found, the struct holds settings to run on (ADR-017, gate 1)
    // Its history had insertions: read through its layout (charge_mode_layout.c; ADR-009's review, B1)
    config_found_t found = load_config_layout(EEPROM_CHARGE_MODE_BASE_ADDR, &charge_mode_config.eeprom_charge_mode_data,
                                              &default_charge_mode_data, sizeof(eeprom_charge_mode_data_t),
                                              &charge_mode_layout);
    // A record that did not read stays as it is on the chip: the value is given in RAM alone
    if (charge_mode_set_acceptance(&charge_mode_config.eeprom_charge_mode_data) && !config_found_amiss(found)) {
        printf("Charge: the acceptance threshold set from the fine stop threshold, %.3f%s\n",
               (double) charge_mode_config.eeprom_charge_mode_data.acceptance_threshold,
               charge_mode_config_save() ? "" : ", not stored");
    }

    charge_mode_settings_register();
    // What the charge keeps for good, while the heap is whole; a charge takes it again if there was no room
    charge_mode_take_kept();
    // What a charge profile's target must pass beside its table's limits: what the digits show at these decimals
    charge_profiles_set_target_check(charge_mode_target_fits);

    return true;
}


bool charge_mode_config_save(void) {
    bool is_ok = save_config(EEPROM_CHARGE_MODE_BASE_ADDR, &charge_mode_config.eeprom_charge_mode_data, sizeof(eeprom_charge_mode_data_t));
    return is_ok;
}


/*
    One target for the unit: the chosen charge profile's (ADR-014), a weight, 0 when not set. The menu's five digits,
    two or three of them decimals, are its view at the decimals the screen shows, and a target is one they can show;
    a change of the decimals keeps every profile's weight (charge_mode_settings.c; review D2, 2026-11-16).
*/
static uint32_t charge_mode_digits_scale(decimal_places_t places) {
    return places == DP_3 ? 1000 : 100;
}


float charge_mode_get_throw_target(void) {
    return charge_mode_config.target_charge_weight;
}


charge_mode_state_t charge_mode_get_state(void) {
    return charge_mode_config.charge_mode_state;
}


const eeprom_charge_mode_data_t *charge_mode_get_stored(void) {
    return &charge_mode_config.eeprom_charge_mode_data;
}


float charge_mode_get_target(void) {
    return charge_profiles_target();
}


bool charge_mode_target_fits_at(float target, decimal_places_t places) {
    double scaled = (double) target * charge_mode_digits_scale(places);
    double rounded = round(scaled);
    // What the digits can show: 0.01 to 999.99 at two decimals, 0.001 to 99.999 at three
    return isfinite(scaled) && fabs(scaled - rounded) <= 1e-3 && rounded >= 1 && rounded <= 99999;
}


const job_desc_t charge_job = {
    .activity = ACTIVITY_CHARGE, .title = "Charge", .word = "Charging", .path = "/api/v1/charge",
};


void charge_mode_weight_text(float weight, char *out, size_t room) {
    if (!isfinite(weight)) {
        snprintf(out, room, "no reading");
        return;
    }
    weight_to_string(out, room, weight, charge_mode_config.eeprom_charge_mode_data.decimal_places == DP_3 ? DP_3 : DP_2);
}


bool charge_mode_target_fits(float target) {
    return charge_mode_target_fits_at(target, charge_mode_config.eeprom_charge_mode_data.decimal_places);
}


charge_start_result_t charge_mode_request_start(activity_by_t by, float target, int powder_profile,
                                                int charge_profile) {
    // A job, a start asked already, or a person at the unit in a mode or a view of the menu's: not taken over
    activity_t asked_before;
    if (activity_get() != ACTIVITY_NONE || activity_start_pending(&asked_before) ||
        !activity_screen_takes_starts()) {
        return CHARGE_START_BUSY;
    }
    // The drivers looked at afresh, as a start at the unit does: a fault is remembered until a mode asks, so the
    // remembered one refused every start over the API after a driver's passing reset (found trying the review's fixes)
    if (!motors_ready()) {
        return CHARGE_START_DRIVER_FAULT;
    }
    if (!scale_reads()) {
        return CHARGE_START_NO_SCALE;
    }
    if (!eeprom_reachable()) {
        return CHARGE_START_NO_STORAGE;
    }
    // The target it would throw: the one given, else the asked charge profile's, else the chosen one's
    const charge_profile_t *asked_profile = charge_profile >= 0 ? charge_profiles_get((uint8_t) charge_profile) : NULL;
    float would_throw = !isnan(target) ? target :
                        (asked_profile != NULL ? asked_profile->target : charge_mode_get_target());
    if (!charge_mode_target_fits(would_throw)) {
        return CHARGE_START_NO_TARGET;
    }
    // The menu takes a start under the activity lock, so the charge profile, its target and its powder are in before
    // it can. A target or a powder given is written into the charge profile the charge then uses (ADR-014)
    activity_lock();
    bool asked = activity_request_start(ACTIVITY_CHARGE, by);
    if (asked) {
        const char * why = charge_profile >= 0 ? charge_profiles_choose((uint8_t) charge_profile) : NULL;
        if (why == NULL && !isnan(target)) {
            why = charge_profiles_set_target(target, by);
        }
        if (why == NULL && powder_profile >= 0) {
            why = charge_profiles_set_powder((uint8_t) powder_profile, by);
        }
        if (why != NULL) {
            printf("Charge: a start's charge profile not written, %s\n", why);
        }
    }
    activity_unlock();
    if (!asked) {
        return CHARGE_START_BUSY;
    }
    activity_wake_screen();
    return CHARGE_START_OK;
}


void charge_mode_get_status(charge_status_t * status) {
    activity_t asked;
    bool running = activity_get() == ACTIVITY_CHARGE;
    if (running && charge_ended_on_fault) {
        status->state = "fault";
    }
    else if (!running && activity_start_pending(&asked) && asked == ACTIVITY_CHARGE) {
        status->state = "starting";
    }
    else if (!running) {
        status->state = "idle";
    }
    else {
        switch (charge_mode_config.charge_mode_state) {
            case CHARGE_MODE_WAIT_FOR_ZERO: status->state = "zeroing"; break;
            case CHARGE_MODE_WAIT_FOR_COMPLETE: status->state = "charging"; break;
            case CHARGE_MODE_WAIT_FOR_CUP_REMOVAL: status->state = "waiting_for_cup_removal"; break;
            case CHARGE_MODE_WAIT_FOR_CUP_RETURN: status->state = "waiting_for_cup_return"; break;
            default: status->state = "idle"; break;
        }
    }
    status->in_throw = activity_in_throw();
    status->throw_number = charge_throw_number;
    status->paused = charge_paused;
    status->target = charge_mode_get_target();
    status->elapsed_s = charge_mode_get_elapsed_s();
    status->last_throw = charge_last_throw;
    status->last_result = charge_last_result;
    status->last_reason = charge_last_reason;
    status->last_weight = charge_last_weight;
    status->last_simulated = charge_last_simulated;
}


float charge_mode_get_elapsed_s(void) {
    if (charge_mode_config.charge_mode_state == CHARGE_MODE_WAIT_FOR_COMPLETE && charge_timer_running) {
        return (float) ((xTaskGetTickCount() - charge_start_tick) * portTICK_PERIOD_MS) / 1000.0f;
    }
    return last_charge_elapsed_seconds;
}
