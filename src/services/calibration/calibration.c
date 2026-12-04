/*
 * ADR-009 step 1: the calibration as a job on the unit (calibration.h). The method is calibration_method.c's; this
 * is its bench on the unit (the motors, the scale, the job's waits), the person's steps, and the records' keeping.
 */
#include <FreeRTOS.h>
#include <task.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chip.h"

#include "activity.h"
#include "calibration.h"
#include "calibration_method.h"
#include "charge_mode.h"
#include "events.h"
#include "jobs.h"
#include "motors.h"
#include "profile.h"
#include "scale.h"
#include "settings.h"
#include "eeprom.h"

#define CALIBRATION_POLL_MS 50          // how often a wait looks for an answer, a stop and the drivers
#define CALIBRATION_READING_WAIT_MS 200 // a watch waits for a reading this long at most before it looks again
#define CALIBRATION_ZERO_WAIT_MS 8000   // the zero asked: steady near 0 within this, or a failure
#define CALIBRATION_STEADY_READINGS 5   // readings that are steady: within two steps of their median
#define CALIBRATION_STEADY_GR 0.04f
#define CALIBRATION_LIFTED_GR 2.0f      // the cup lifted: the reading this far below zero, and steady
#define CALIBRATION_CUP_LEAST 2.0f      // a cup filled to less than this is nothing poured, as a lift the other way
#define CALIBRATION_LOST_INTERVALS 10u  // a run with no reading for this many of the scale's intervals, and
#define CALIBRATION_LOST_MIN_MS 1000u   // never under this, has lost the scale (the charge's rule, ADR-013)
#define CALIBRATION_FILL_RPS 2.0f       // the coarse tube's speed while it pours the fill
#define CALIBRATION_FILL_POLL_MS 20     // how often the fill looks at its pour
#define CALIBRATION_DETENT_TURNS 0.25f  // a detent of the knob while filling: 2.5 gr of AR2209, 0.125 s at 2 rev/s
#define CALIBRATION_MARGIN_MOST 1.0f    // the most the steady and zero margins hold (their settings' max)
#define CALIBRATION_PER_TURN_MOST 100.0f    // the most a powder's weight a turn holds (its setting's max)


// The job's state, read by the API, the console and the screen under the activity's lock
static volatile calibration_part_t asked_part = CALIBRATION_PART_NONE;
static volatile int asked_profile = -1;
static calibration_status_t status;    // its state NULL until the first part: idle
static volatile bool running = false;

// The person's answer, given from another task, taken by the job
typedef enum {
    ANSWER_NONE = 0,
    ANSWER_NEXT,
    ANSWER_FULL,
    ANSWER_KEEP,
    ANSWER_DONE,
    ANSWER_GO_ON,
    ANSWER_SAVE,
} answer_t;
static volatile answer_t answer_given = ANSWER_NONE;
static volatile activity_by_t answer_by = ACTIVITY_BY_BUTTON;     // who gave it: the API, the console or a button

// How the job ended: who stopped it, and why; ending once a stop or a fault was taken
static activity_by_t end_by = ACTIVITY_BY_BUTTON;
static event_reason_t end_reason = EVENT_REASON_STOPPED;
static bool ending = false;


const char *calibration_part_name(calibration_part_t part) {
    static const char *const names[] = {NULL, "cup", "scale", "powder"};
    return part <= CALIBRATION_PART_POWDER ? names[part] : NULL;
}


const char *calibration_step_name(calibration_step_t step) {
    static const char *const names[] = {NULL, "cup_on", "zeroing", "fill", "keep", "empty", "running", "paused",
                                        "result", "failed"};
    return step <= CALIBRATION_STEP_FAILED ? names[step] : NULL;
}


calibration_part_t calibration_part_from_name(const char *name) {
    for (calibration_part_t part = CALIBRATION_PART_CUP; part <= CALIBRATION_PART_POWDER; part += 1) {
        if (name != NULL && strcmp(name, calibration_part_name(part)) == 0) {
            return part;
        }
    }
    return CALIBRATION_PART_NONE;
}


static void calibration_log(event_kind_t kind, activity_by_t by, event_reason_t reason, float value) {
    event_t event = {.source = EVENT_SOURCE_CALIBRATION, .kind = (uint8_t) kind, .by = (uint8_t) by,
                     .reason = (uint8_t) reason, .value = value, .text = calibration_part_name(status.part)};
    events_add(&event);
}


static void set_step(calibration_step_t step, const char *line) {
    activity_lock();
    status.step = step;
    if (line != NULL) {
        snprintf(status.line, sizeof(status.line), "%s", line);
    }
    activity_unlock();
    activity_wake_screen();
}


// A stop asked, or a motor driver not OK: the job ends. True when it is to end
static bool calibration_should_end(void) {
    activity_by_t by;
    if (ending) {
        return true;
    }
    if (activity_take_stop(&by)) {
        end_by = by;
        // A stop at a failure acknowledges it: the part still ended failed
        if (end_reason != EVENT_REASON_FAILED) {
            end_reason = EVENT_REASON_STOPPED;
        }
        ending = true;
    }
    else if (motors_get_fault() != NULL) {
        end_by = ACTIVITY_BY_UNIT;
        end_reason = EVENT_REASON_FAULT;
        ending = true;
    }
    return ending;
}


// Wait for the person's answer, one of two; the answer taken, or ANSWER_NONE when the job is to end
static answer_t wait_answer(answer_t expected, answer_t also) {
    while (true) {
        if (calibration_should_end()) {
            return ANSWER_NONE;
        }
        activity_lock();
        answer_t given = answer_given;
        answer_given = ANSWER_NONE;
        activity_unlock();
        if (given == expected || (also != ANSWER_NONE && given == also)) {
            return given;
        }
        jobs_wait(CALIBRATION_POLL_MS);
    }
}


// The latest few readings, to tell when the scale is steady
static float recent[CALIBRATION_STEADY_READINGS];
static int recent_count = 0;

static void recent_add(float weight) {
    memmove(recent, recent + 1, sizeof(float) * (CALIBRATION_STEADY_READINGS - 1));
    recent[CALIBRATION_STEADY_READINGS - 1] = weight;
    if (recent_count < CALIBRATION_STEADY_READINGS) {
        recent_count += 1;
    }
}


// Steady: the last readings within CALIBRATION_STEADY_GR of each other; their middle into *weight
static bool recent_steady(float *weight) {
    if (recent_count < CALIBRATION_STEADY_READINGS) {
        return false;
    }
    float low = recent[0];
    float high = recent[0];
    for (int idx = 1; idx < CALIBRATION_STEADY_READINGS; idx += 1) {
        low = fminf(low, recent[idx]);
        high = fmaxf(high, recent[idx]);
    }
    *weight = (low + high) / 2.0f;
    return high - low <= CALIBRATION_STEADY_GR;
}


/*
 * Wait until the reading, steady, meets a test (NULL: any steady reading); within timeout_ms (0: no end). The
 * reading into *weight. False when the job is to end or the time ran out (then *weight is NAN)
 */
static bool wait_steady(bool (*test)(float weight), uint32_t timeout_ms, float *weight) {
    uint64_t start = chip_time_us();
    recent_count = 0;
    *weight = NAN;
    while (true) {
        if (calibration_should_end()) {
            return false;
        }
        float reading;
        if (scale_block_wait_for_next_measurement(CALIBRATION_READING_WAIT_MS, &reading) && isfinite(reading)) {
            recent_add(reading);
            float steady;
            if (recent_steady(&steady) && (test == NULL || test(steady))) {
                *weight = steady;
                return true;
            }
        }
        if (timeout_ms > 0 && chip_time_us() - start > (uint64_t) timeout_ms * 1000u) {
            return false;
        }
    }
}


static bool near_zero(float weight) {
    return fabsf(weight) <= CALIBRATION_STEADY_GR;
}


// --- The method's bench on the unit

static motor_select_t motor_of(int tube) {
    return tube == CALIBRATION_FINE ? SELECT_FINE_TRICKLER_MOTOR : SELECT_COARSE_TRICKLER_MOTOR;
}


static void bench_set_speed(void *ctx, int tube, float rps) {
    (void) ctx;
    motor_set_speed(motor_of(tube), rps);
}


static void fail(const char *failure);

// Why a run ended that the person must hear (the cup lifted, the scale silent); the part then fails with it
static char bench_trouble[CALIBRATION_FAILURE_LEN] = "";

/*
 * The run's readings. A reading the cup's own lift under the part's zero is the cup lifted, and no reading for the
 * scale's lost time is the scale lost: either ends the run (-1, as a stop does) with bench_trouble said, so a lift or
 * a silent scale never becomes a record (2026-11-25: a cup lifted for 5 s made a lag of 235 gr/s at 0 ms)
 */
static int bench_watch(void *ctx, float seconds, calibration_sample_t *out, int room) {
    (void) ctx;
    uint32_t usual_ms = scale_get_usual_interval_ms();
    uint64_t lost_us = (uint64_t) (usual_ms * CALIBRATION_LOST_INTERVALS > CALIBRATION_LOST_MIN_MS ?
                                   usual_ms * CALIBRATION_LOST_INTERVALS : CALIBRATION_LOST_MIN_MS) * 1000u;
    uint64_t start = chip_time_us();
    uint64_t end = start + (uint64_t) (seconds * 1e6f);
    uint64_t last_reading = start;
    int count = 0;
    while (true) {
        if (calibration_should_end()) {
            return -1;
        }
        uint64_t now = chip_time_us();
        if (now >= end) {
            return count;
        }
        if (now - last_reading >= lost_us) {
            snprintf(bench_trouble, sizeof(bench_trouble), "Scale: no reading");
            return -1;
        }
        uint32_t wait_ms = (uint32_t) ((end - now) / 1000u);
        if (wait_ms > CALIBRATION_READING_WAIT_MS) {
            wait_ms = CALIBRATION_READING_WAIT_MS;
        }
        float reading;
        if (!scale_block_wait_for_next_measurement(wait_ms > 0 ? wait_ms : 1, &reading) || !isfinite(reading)) {
            continue;
        }
        last_reading = chip_time_us();
        if (reading <= -CALIBRATION_LIFTED_GR) {
            snprintf(bench_trouble, sizeof(bench_trouble), "Cup: lifted mid-run");
            return -1;
        }
        if (count < room) {
            out[count].t_s = (float) (last_reading - start) / 1e6f;
            out[count].weight = reading;
            count += 1;
        }
    }
}


// A part's method ended early: a failure the person hears when the watch saw trouble, else a stop or a fault
static void ended_early(void) {
    if (bench_trouble[0] != '\0' && !ending) {
        fail(bench_trouble);
    }
}


static bool bench_cup_full(void *ctx, float held, float most) {
    (void) ctx;
    // Said against the cup's capacity, as a person knows it (the next run's most, held + most, read as a capacity)
    (void) most;
    float capacity = charge_mode_get_stored()->cup_capacity;
    capacity = capacity > 0.0f ? capacity : CALIBRATION_DEFAULT_CAPACITY;
    char line[40];
    snprintf(line, sizeof(line), "It holds %.0f of %.0f", (double) held, (double) capacity);
    calibration_step_t was = status.step;
    set_step(CALIBRATION_STEP_PAUSED, line);
    calibration_log(EVENT_PAUSED, ACTIVITY_BY_UNIT, EVENT_REASON_NONE, held);
    if (wait_answer(ANSWER_GO_ON, ANSWER_NONE) == ANSWER_NONE) {
        return false;
    }
    calibration_log(EVENT_RESUMED, ACTIVITY_BY_UNIT, EVENT_REASON_NONE, 0.0f);
    set_step(was, "");
    return true;
}


static void bench_report(void *ctx, int percent, const char *line) {
    (void) ctx;
    activity_lock();
    status.progress = percent;
    snprintf(status.line, sizeof(status.line), "%s", line);
    activity_unlock();
}


static calibration_bench_t unit_bench = {
    .ctx = NULL,
    .set_speed = bench_set_speed,
    .watch = bench_watch,
    .cup_full = bench_cup_full,
    .report = bench_report,
};


// --- The parts

static void fail(const char *failure);

// The empty cup on the scale, and the scale zeroed with it. False when the job is to end or failed
static bool cup_on_and_zero(void) {
    set_step(CALIBRATION_STEP_CUP_ON, "Put the empty cup on the scale");
    if (wait_answer(ANSWER_NEXT, ANSWER_NONE) == ANSWER_NONE) {
        return false;
    }
    set_step(CALIBRATION_STEP_ZEROING, "Zeroing");
    scale_ask_zero();
    float weight;
    if (!wait_steady(near_zero, CALIBRATION_ZERO_WAIT_MS, &weight)) {
        if (!ending) {
            fail("Scale: no steady zero");
        }
        return false;
    }
    return true;
}


// What the scale's settings hold, as the method takes it
static void scale_records(calibration_scale_record_t *record) {
    memset(record, 0, sizeof(*record));
    const eeprom_scale_data_t *stored = scale_get_stored();
    record->settle_s = stored->settle_ms >= 0.0f ? stored->settle_ms / 1000.0f : NAN;
    for (int idx = 0; idx < SCALE_LAG_POINTS && idx < CALIBRATION_LAG_POINTS; idx += 1) {
        if (stored->lag[idx].flow_per_s >= 0.0f && stored->lag[idx].lag_ms >= 0.0f) {
            record->lag_flow_per_s[record->lag_count] = stored->lag[idx].flow_per_s;
            record->lag_s[record->lag_count] = stored->lag[idx].lag_ms / 1000.0f;
            record->lag_count += 1;
        }
    }
}


static void fail(const char *failure) {
    activity_lock();
    snprintf(status.failure, sizeof(status.failure), "%s", failure);
    end_reason = EVENT_REASON_FAILED;
    activity_unlock();
    set_step(CALIBRATION_STEP_FAILED, failure);
    wait_answer(ANSWER_DONE, ANSWER_NONE);
}


// The fill: the coarse tube turns while a pour has turns to go (each counted down by its speed and the time), until
// the person says Full; the tubes still after it. ANSWER_FULL, or ANSWER_NONE when the job is to end
static float pour_left = 0.0f;

static answer_t fill_until_full(void) {
    float rps = fminf(CALIBRATION_FILL_RPS, (float) get_motor_max_speed(SELECT_COARSE_TRICKLER_MOTOR));
    uint64_t last = chip_time_us();
    int turning = 0;            // the way the tube was set to turn: 1 forward, -1 back, 0 still
    answer_t given = ANSWER_NONE;
    activity_lock();
    pour_left = 0.0f;
    answer_given = ANSWER_NONE;
    activity_unlock();
    while (!calibration_should_end()) {
        uint64_t now = chip_time_us();
        float elapsed = (float) (now - last) / 1e6f;
        last = now;
        activity_lock();
        // Counted down toward 0 by the turning the tube did its own way; a turn asked the other way meanwhile stands
        if (turning > 0 && pour_left > 0.0f) {
            pour_left = fmaxf(0.0f, pour_left - rps * elapsed);
        }
        else if (turning < 0 && pour_left < 0.0f) {
            pour_left = fminf(0.0f, pour_left + rps * elapsed);
        }
        int way = pour_left > 0.0f ? 1 : (pour_left < 0.0f ? -1 : 0);
        status.pouring = way != 0;
        status.pour_turns = pour_left;
        if (answer_given == ANSWER_FULL) {
            given = ANSWER_FULL;
        }
        answer_given = ANSWER_NONE;
        activity_unlock();
        if (given == ANSWER_FULL) {
            break;
        }
        if (way != turning) {
            motor_set_speed(SELECT_COARSE_TRICKLER_MOTOR, (float) way * rps);
            turning = way;
        }
        jobs_wait(CALIBRATION_FILL_POLL_MS);
    }
    motor_set_speed(SELECT_BOTH_MOTOR, 0.0f);
    activity_lock();
    pour_left = 0.0f;
    status.pouring = false;
    status.pour_turns = 0.0f;
    activity_unlock();
    return given;
}


static void run_cup(void) {
    if (!cup_on_and_zero()) {
        return;
    }
    // Filled by the person straight after the zero (the cup's own weight is read by nothing: the PR's review, O1), a
    // pour at a time from the knob, the web, the API or the console
    float weight;
    set_step(CALIBRATION_STEP_FILL, "Rotate to dispense");
    answer_t given = fill_until_full();
    if (given == ANSWER_NONE) {
        return;
    }
    if (!wait_steady(NULL, 0, &weight)) {
        return;
    }
    // "It's full" with next to nothing poured is no capacity: kept, every later run would pause for an empty cup
    if (weight < CALIBRATION_CUP_LEAST) {
        fail("Cup: nothing poured");
        return;
    }
    activity_lock();
    status.capacity = weight;
    activity_unlock();
    set_step(CALIBRATION_STEP_KEEP, "Keep it as its capacity?");
    if (wait_answer(ANSWER_KEEP, ANSWER_NONE) == ANSWER_NONE) {
        return;
    }
    char text[16];
    snprintf(text, sizeof(text), "%.2f", (double) status.capacity);
    activity_lock();
    activity_by_t kept_by = answer_by;      // who answered Keep
    activity_unlock();
    const char *why = settings_write_by("settings/charge", "cup_capacity", text, kept_by);
    why = why != NULL ? why : settings_store_by("settings/charge", kept_by);
    if (why != NULL) {
        printf("Calibration: the cup not kept, %s\n", why);
        fail("Cup: not kept");
        return;
    }
    calibration_log(EVENT_STORED, ACTIVITY_BY_UNIT, EVENT_REASON_NONE, status.capacity);
    set_step(CALIBRATION_STEP_EMPTY, "Empty the cup");
    wait_answer(ANSWER_DONE, ANSWER_NONE);
}


// The cup's capacity as stored, and the powder in it now, for the method's pauses
static void cup_for_method(void) {
    float capacity = charge_mode_get_stored()->cup_capacity;
    calibration_cup(capacity > 0.0f ? capacity : NAN, scale_get_current_measurement());
}


static bool wait_result(void) {
    set_step(CALIBRATION_STEP_RESULT, "");
    calibration_log(EVENT_FINISHED, ACTIVITY_BY_UNIT, EVENT_REASON_NONE, 0.0f);
    return wait_answer(ANSWER_SAVE, ANSWER_NONE) == ANSWER_SAVE;
}


static void run_scale(void) {
    if (!cup_on_and_zero()) {
        return;
    }
    cup_for_method();
    set_step(CALIBRATION_STEP_RUNNING, "");
    calibration_scale_record_t record;
    if (calibration_scale_part(&unit_bench, &record) == CALIBRATION_STOPPED) {
        ended_early();
        return;
    }
    activity_lock();
    status.scale = record;
    activity_unlock();
    if (isnan(record.settle_s) && record.lag_count == 0) {
        fail(record.failure[0] != '\0' ? record.failure : "Scale: nothing measured");
        return;
    }
    wait_result();      // kept by calibration_save(), from the result step
}


static void run_powder(void) {
    if (!cup_on_and_zero()) {
        return;
    }
    cup_for_method();
    const profile_t *profile = profile_get((uint16_t) status.profile);
    activity_lock();
    status.was_fine_rps = profile->fine_min_flow_speed_rps;
    status.was_coarse_rps = profile->coarse_min_flow_speed_rps;
    status.was_fine_per_turn = profile->fine_weight_per_turn > 0.0f ? profile->fine_weight_per_turn : NAN;
    status.was_coarse_per_turn = profile->coarse_weight_per_turn > 0.0f ? profile->coarse_weight_per_turn : NAN;
    activity_unlock();
    calibration_scale_record_t scale;
    scale_records(&scale);
    set_step(CALIBRATION_STEP_RUNNING, "");
    calibration_speeds_record_t fine;
    calibration_speeds_record_t coarse;
    if (calibration_speeds_part(&unit_bench, CALIBRATION_FINE, get_motor_min_speed(SELECT_FINE_TRICKLER_MOTOR),
                                get_motor_max_speed(SELECT_FINE_TRICKLER_MOTOR), &scale, &fine) ==
        CALIBRATION_STOPPED) {
        ended_early();
        return;
    }
    if (calibration_speeds_part(&unit_bench, CALIBRATION_COARSE, get_motor_min_speed(SELECT_COARSE_TRICKLER_MOTOR),
                                get_motor_max_speed(SELECT_COARSE_TRICKLER_MOTOR), &scale, &coarse) ==
        CALIBRATION_STOPPED) {
        ended_early();
        return;
    }
    activity_lock();
    status.fine = fine;
    status.coarse = coarse;
    activity_unlock();
    if (isnan(fine.least_rps) && isnan(coarse.least_rps)) {
        fail(fine.failure[0] != '\0' ? fine.failure : coarse.failure);
        return;
    }
    wait_result();
}


// The room the method keeps a run's readings in, from the heap while a part runs: false when there is none
static bool bench_room(bool take) {
    if (!take) {
        vPortFree(unit_bench.during);
        unit_bench.during = NULL;
        unit_bench.after = NULL;
        return true;
    }
    unit_bench.during = pvPortMalloc(sizeof(calibration_sample_t) * (CALIBRATION_DURING_MAX + CALIBRATION_AFTER_MAX));
    unit_bench.after = unit_bench.during != NULL ? unit_bench.during + CALIBRATION_DURING_MAX : NULL;
    return unit_bench.during != NULL;
}


uint8_t calibration_job_run(void) {
    if (!motors_ready()) {
        printf("Calibration: not started, %s\n", motors_get_fault());
        return JOBS_EXIT_MOTOR_FAULT;
    }
    activity_lock();
    calibration_part_t part = asked_part;
    memset(&status, 0, sizeof(status));
    status.state = "running";
    status.part = part;
    status.profile = part == CALIBRATION_PART_POWDER ?
                     (asked_profile >= 0 ? asked_profile : (int) profile_get_selected_idx()) : -1;
    status.capacity = NAN;
    status.scale.settle_s = NAN;
    status.fine.least_rps = NAN;
    status.coarse.least_rps = NAN;
    status.was_fine_rps = NAN;
    status.was_coarse_rps = NAN;
    status.was_fine_per_turn = NAN;
    status.was_coarse_per_turn = NAN;
    answer_given = ANSWER_NONE;
    bench_trouble[0] = '\0';
    running = true;
    activity_unlock();
    activity_job_begin(ACTIVITY_CALIBRATION);
    status.by = activity_by_name(activity_job_by());
    end_by = ACTIVITY_BY_UNIT;
    end_reason = EVENT_REASON_FINISHED;
    ending = false;
    calibration_log(EVENT_STARTED, activity_job_by(), EVENT_REASON_NONE, 0.0f);
    motor_enable(SELECT_COARSE_TRICKLER_MOTOR, true);
    motor_enable(SELECT_FINE_TRICKLER_MOTOR, true);

    if (part != CALIBRATION_PART_CUP && !bench_room(true)) {
        fail("No memory for the runs");
    }
    else {
        switch (part) {
            case CALIBRATION_PART_CUP:
                run_cup();
                break;
            case CALIBRATION_PART_SCALE:
                run_scale();
                break;
            case CALIBRATION_PART_POWDER:
                run_powder();
                break;
            default:
                break;
        }
        bench_room(false);
    }

    motor_set_speed(SELECT_BOTH_MOTOR, 0.0f);
    motor_enable(SELECT_COARSE_TRICKLER_MOTOR, false);
    motor_enable(SELECT_FINE_TRICKLER_MOTOR, false);
    calibration_log(EVENT_STOPPED, end_by, end_reason, 0.0f);
    activity_lock();
    running = false;
    status.state = "idle";
    status.part = CALIBRATION_PART_NONE;
    status.profile = -1;
    status.step = CALIBRATION_STEP_NONE;
    activity_unlock();
    activity_job_end();
    return JOBS_EXIT_MAIN_MENU;
}


calibration_start_result_t calibration_request_start(calibration_part_t part, int profile, activity_by_t by) {
    activity_t asked_before;
    if (part == CALIBRATION_PART_NONE || activity_get() != ACTIVITY_NONE || activity_start_pending(&asked_before) ||
        !activity_screen_takes_starts()) {
        return CALIBRATION_START_BUSY;
    }
    if (!motors_ready()) {
        return CALIBRATION_START_DRIVER_FAULT;
    }
    if (!scale_reads()) {
        return CALIBRATION_START_NO_SCALE;
    }
    if (!eeprom_reachable()) {
        return CALIBRATION_START_NO_STORAGE;
    }
    // The part and powder set with the request, under the lock the menu takes a start under: a start that lost to
    // another's never writes over what the one taken asked
    int asked = profile_get(profile >= 0 ? (uint16_t) profile : 0xFFFFu) != NULL ? profile : -1;
    activity_lock();
    bool taken = activity_request_start(ACTIVITY_CALIBRATION, by);
    if (taken) {
        asked_part = part;
        asked_profile = asked;
    }
    activity_unlock();
    if (!taken) {
        return CALIBRATION_START_BUSY;
    }
    activity_wake_screen();
    return CALIBRATION_START_OK;
}


// The step a status is at, as its part's flow describes it; NULL at none
static const job_step_t *step_of(const calibration_status_t *at) {
    return job_steps_find(job_steps_flow(&calibration_job, calibration_part_name(at->part)),
                          calibration_step_name(at->step));
}


// What the step's answer tells the job's wait (the result's is its save)
static answer_t answer_at(calibration_step_t step) {
    switch (step) {
        case CALIBRATION_STEP_CUP_ON: return ANSWER_NEXT;
        case CALIBRATION_STEP_FILL: return ANSWER_FULL;
        case CALIBRATION_STEP_KEEP: return ANSWER_KEEP;
        case CALIBRATION_STEP_EMPTY:
        case CALIBRATION_STEP_FAILED: return ANSWER_DONE;
        case CALIBRATION_STEP_PAUSED: return ANSWER_GO_ON;
        default: return ANSWER_NONE;
    }
}


// The answer checked against the step's own key (calibration_steps.c); at the result it is the save
job_answer_result_t calibration_job_answer(const char *word, activity_by_t by, char *why, size_t room) {
    why[0] = '\0';
    activity_lock();
    bool run = running;
    calibration_step_t step = status.step;
    const job_step_t *at = step_of(&status);
    activity_unlock();
    if (!run) {
        return JOB_ANSWER_NO_JOB;
    }
    if (!job_steps_is_answer(at, word)) {
        return JOB_ANSWER_NOT_NOW;
    }
    if (step == CALIBRATION_STEP_RESULT) {
        return calibration_save(by, why, room) ? JOB_ANSWER_OK : (why[0] != '\0' ? JOB_ANSWER_REFUSED :
                                                                   JOB_ANSWER_NOT_NOW);
    }
    job_answer_result_t result = JOB_ANSWER_NOT_NOW;
    activity_lock();
    if (running && status.step == step && answer_at(step) != ANSWER_NONE) {
        answer_given = answer_at(step);
        answer_by = by;
        result = JOB_ANSWER_OK;
    }
    activity_unlock();
    if (result == JOB_ANSWER_OK) {
        jobs_wake();
    }
    return result;
}


calibration_answer_result_t calibration_answer(const char *answer, activity_by_t by) {
    char why[128];
    switch (calibration_job_answer(answer, by, why, sizeof(why))) {
        case JOB_ANSWER_OK: return CALIBRATION_ANSWER_OK;
        case JOB_ANSWER_NO_JOB: return CALIBRATION_ANSWER_NO_JOB;
        default: return CALIBRATION_ANSWER_NOT_NOW;
    }
}


bool calibration_pour(float turns) {
    activity_lock();
    bool filling = running && status.step == CALIBRATION_STEP_FILL && isfinite(turns) && turns != 0.0f;
    if (filling) {
        turns = fmaxf(-CALIBRATION_POUR_MOST_TURNS, fminf(turns, CALIBRATION_POUR_MOST_TURNS));
        // The same way: extended, never added to; the other way: replaces it
        if (turns > 0.0f) {
            pour_left = pour_left > 0.0f ? fmaxf(pour_left, turns) : turns;
        }
        else {
            pour_left = pour_left < 0.0f ? fminf(pour_left, turns) : turns;
        }
        status.pour_turns = pour_left;
    }
    activity_unlock();
    if (filling) {
        jobs_wake();
    }
    return filling;
}


bool calibration_pour_detent(bool forward) {
    return calibration_pour(forward ? CALIBRATION_DETENT_TURNS : -CALIBRATION_DETENT_TURNS);
}


// A number as the settings' text, or "null" for NAN
static void setting_text(char *text, size_t room, float value, float scale) {
    if (isnan(value)) {
        snprintf(text, room, "null");
    }
    else {
        snprintf(text, room, "%.4f", (double) (value * scale));
    }
}


// A tube's weight a turn worth keeping: measured, and within what its setting holds (else a line, and not kept)
static bool kept_per_turn(float per_turn, const char *tube) {
    if (!isfinite(per_turn) || per_turn <= 0.0f) {
        return false;
    }
    if (per_turn > CALIBRATION_PER_TURN_MOST) {
        printf("Calibration: the %s tube's weight a turn %.4g is past what the setting holds: not kept\n", tube,
               (double) per_turn);
        return false;
    }
    return true;
}


bool calibration_margin_kept(const calibration_scale_record_t *scale, float *margin) {
    *margin = calibration_rest_margin(scale);
    return isfinite(*margin) && *margin <= CALIBRATION_MARGIN_MOST;
}


#define SCALE_SAVED_FIELDS (1 + 2 * CALIBRATION_LAG_POINTS)
#define SAVED_TEXT 16

/*
 * The scale's records, all or nothing: the charge's steady and zero margins from the scale's own noise (ADR-009,
 * 2026-11-26) written first, not stored; then the scale's fields checked whole and stored; refused, the margins are
 * put back as they were. NULL when kept, else why not (in refused)
 */
static const char *save_scale(const calibration_status_t *found, activity_by_t by, char *refused, size_t room) {
    static const char *const names[SCALE_SAVED_FIELDS] = {
        "settle_ms", "lag_1_flow_per_s", "lag_1_ms", "lag_2_flow_per_s", "lag_2_ms", "lag_3_flow_per_s", "lag_3_ms",
        "lag_4_flow_per_s", "lag_4_ms", "lag_5_flow_per_s", "lag_5_ms"};
    static const char *const margin_names[2] = {"steady_sd_margin", "zero_mean_margin"};
    char was[2][SAVED_TEXT];
    float margin;
    bool margins = calibration_margin_kept(&found->scale, &margin);
    const char *why = NULL;
    if (margins) {
        char text[SAVED_TEXT];
        snprintf(text, sizeof(text), "%.6g", (double) margin);
        for (int idx = 0; idx < 2; idx += 1) {
            if (!settings_read_text("settings/charge", margin_names[idx], was[idx], sizeof(was[idx]))) {
                return "the charge's margins were not read";
            }
        }
        for (int idx = 0; idx < 2 && why == NULL; idx += 1) {
            why = settings_write_by("settings/charge", margin_names[idx], text, by);
        }
    }
    else {
        printf("Calibration: the margins kept as they are (the scale's step %.6g)\n", (double) found->scale.step);
    }
    if (why == NULL) {
        char values[SCALE_SAVED_FIELDS][SAVED_TEXT];
        const char *texts[SCALE_SAVED_FIELDS];
        setting_text(values[0], sizeof(values[0]), found->scale.settle_s, 1000.0f);
        for (int idx = 0; idx < CALIBRATION_LAG_POINTS; idx += 1) {
            bool measured = idx < found->scale.lag_count;
            setting_text(values[1 + 2 * idx], SAVED_TEXT, measured ? found->scale.lag_flow_per_s[idx] : NAN, 1.0f);
            setting_text(values[2 + 2 * idx], SAVED_TEXT, measured ? found->scale.lag_s[idx] : NAN, 1000.0f);
        }
        for (int idx = 0; idx < SCALE_SAVED_FIELDS; idx += 1) {
            texts[idx] = values[idx];
        }
        why = settings_write_and_store_by("settings/scale", names, texts, SCALE_SAVED_FIELDS, by);
    }
    if (why != NULL) {
        // The refusal's words kept before the put-back writes could overwrite them
        snprintf(refused, room, "%s", why);
        for (int idx = 0; margins && idx < 2; idx += 1) {
            if (settings_write_by("settings/charge", margin_names[idx], was[idx], by) != NULL) {
                printf("Calibration: the charge's %s not put back\n", margin_names[idx]);
            }
        }
        return refused;
    }
    return margins ? settings_store_by("settings/charge", by) : NULL;
}


/*
 * A powder's records, its least speeds and weights a turn, checked whole and stored, or refused whole. A weight a
 * turn past what its setting holds is left out with a line, not a Save refused whole (the review's N11)
 */
static const char *save_powder(const calibration_status_t *found, activity_by_t by) {
    const char *names[4];
    char values[4][SAVED_TEXT];
    const char *texts[4];
    size_t count = 0;
    const struct {
        const char *name;
        float value;
        bool kept;
    } fields[4] = {
        {"fine_min_speed_rps", found->fine.least_rps, !isnan(found->fine.least_rps)},
        {"fine_weight_per_turn", found->fine.stream_per_turn, kept_per_turn(found->fine.stream_per_turn, "fine")},
        {"coarse_min_speed_rps", found->coarse.least_rps, !isnan(found->coarse.least_rps)},
        {"coarse_weight_per_turn", found->coarse.stream_per_turn,
         kept_per_turn(found->coarse.stream_per_turn, "coarse")},
    };
    for (int idx = 0; idx < 4; idx += 1) {
        if (fields[idx].kept) {
            names[count] = fields[idx].name;
            snprintf(values[count], SAVED_TEXT, "%.4f", (double) fields[idx].value);
            texts[count] = values[count];
            count += 1;
        }
    }
    char path[32];
    snprintf(path, sizeof(path), "powder_profiles/%d", found->profile);
    return settings_write_and_store_by(path, names, texts, count, by);
}


bool calibration_save(activity_by_t by, char *why, size_t room) {
    why[0] = '\0';
    activity_lock();
    bool at_result = running && status.step == CALIBRATION_STEP_RESULT;
    calibration_status_t found = status;
    activity_unlock();
    if (!at_result) {
        return false;
    }
    const char *refused = found.part == CALIBRATION_PART_SCALE ? save_scale(&found, by, why, room) :
                          found.part == CALIBRATION_PART_POWDER ? save_powder(&found, by) : NULL;
    if (refused != NULL) {
        if (refused != why) {
            snprintf(why, room, "%s", refused);
        }
        printf("Calibration: not kept, %s\n", why);
        return false;
    }
    calibration_log(EVENT_STORED, ACTIVITY_BY_UNIT, EVENT_REASON_NONE, 0.0f);
    activity_lock();
    answer_given = ANSWER_SAVE;
    activity_unlock();
    jobs_wake();
    return true;
}


void calibration_get_status(calibration_status_t *out) {
    activity_lock();
    *out = status;
    if (out->state == NULL) {
        out->state = "idle";
    }
    activity_t asked;
    if (out->state == NULL) {
        out->profile = -1;
    }
    if (!running && activity_start_pending(&asked) && asked == ACTIVITY_CALIBRATION) {
        out->state = "starting";
        out->part = asked_part;
        out->profile = asked_part == CALIBRATION_PART_POWDER ? asked_profile : -1;
    }
    activity_unlock();
    out->weight = scale_get_current_measurement();
}


// A result's line: a label and its value, a heading in bold
static void view_row(job_view_t *view, bool bold, const char *label, const char *value) {
    if (view->row_count == JOB_VIEW_ROWS) {
        return;
    }
    snprintf(view->row_label[view->row_count], JOB_VIEW_TEXT, "%s", label);
    snprintf(view->row_value[view->row_count], JOB_VIEW_TEXT, "%s", value);
    view->row_bold[view->row_count] = bold;
    view->row_count += 1;
}


// The result's lines: the scale's records, or the powder's least speeds beside what they were; why an item was not
// found is the note under them
static void view_result(job_view_t *view, const calibration_status_t *cal) {
    char value[JOB_VIEW_TEXT];
    float seconds;
    float poured;
    const char *failure;
    if (cal->part == CALIBRATION_PART_SCALE) {
        if (isnan(cal->scale.settle_s)) {
            snprintf(value, sizeof(value), "Not found");
        }
        else {
            snprintf(value, sizeof(value), "%.2f s", (double) cal->scale.settle_s);
        }
        view_row(view, false, "Settle time", value);
        if (cal->scale.lag_count > 0) {
            snprintf(value, sizeof(value), "%.2f s", (double) cal->scale.lag_s[0]);
            view_row(view, false, "Lag, slow flow", value);
            snprintf(value, sizeof(value), "%.2f s", (double) cal->scale.lag_s[cal->scale.lag_count - 1]);
            view_row(view, false, "Lag, fast flow", value);
        }
        // What Keep writes into the charge's steady and zero margins, only when it writes them
        float margin;
        if (calibration_margin_kept(&cal->scale, &margin)) {
            snprintf(value, sizeof(value), "%.3f", (double) margin);
            view_row(view, false, "Charge margins", value);
        }
        seconds = cal->scale.seconds;
        poured = cal->scale.poured;
        failure = cal->scale.failure;
    }
    else {
        const calibration_speeds_record_t *tubes[2] = {&cal->fine, &cal->coarse};
        const float was[2] = {cal->was_fine_rps, cal->was_coarse_rps};
        for (int idx = 0; idx < 2; idx += 1) {
            view_row(view, true, idx == 0 ? "Fine tube" : "Coarse tube", "");
            if (isnan(tubes[idx]->least_rps)) {
                snprintf(value, sizeof(value), "Not found");
            }
            else {
                snprintf(value, sizeof(value), "%.2f rev/s", (double) tubes[idx]->least_rps);
            }
            view_row(view, false, "Minimum", value);
            snprintf(value, sizeof(value), "%.2f rev/s", (double) was[idx]);
            view_row(view, false, "Was", value);
            if (idx == 0) {
                // Its weight a turn, kept as step 2's first figure for this powder
                if (isfinite(cal->fine.stream_per_turn) && cal->fine.stream_per_turn > 0.0f) {
                    snprintf(value, sizeof(value), "%.3f", (double) cal->fine.stream_per_turn);
                }
                else {
                    snprintf(value, sizeof(value), "Not found");
                }
                view_row(view, false, "A turn", value);
            }
        }
        seconds = cal->fine.seconds + cal->coarse.seconds;
        poured = cal->fine.poured + cal->coarse.poured;
        failure = cal->fine.failure[0] != '\0' ? cal->fine.failure : cal->coarse.failure;
    }
    snprintf(value, sizeof(value), "%.1f min, %.0f", (double) (seconds / 60.0f), (double) poured);
    view_row(view, false, "Took", value);
    snprintf(view->note, sizeof(view->note), "%s", failure);
}


void calibration_view(job_view_t *view) {
    calibration_status_t cal;
    calibration_get_status(&cal);
    memset(view, 0, sizeof(*view));
    view->step = step_of(&cal);
    view->part = calibration_part_name(cal.part);
    view->of = (int16_t) (cal.part == CALIBRATION_PART_POWDER ? cal.profile : -1);
    // A part's own screens have its title: the cup's, the scale's, or the powder's name
    const char *title = cal.part == CALIBRATION_PART_POWDER && cal.profile >= 0 ?
                        profile_get_name((uint16_t) cal.profile) :
                        (cal.part == CALIBRATION_PART_SCALE ? "Scale" : "Cup");
    snprintf(view->title, sizeof(view->title), "%s", title);
    switch (cal.step) {
        case CALIBRATION_STEP_CUP_ON:
            // The powder calibrated is the one in the hopper
            snprintf(view->text, sizeof(view->text), "%s", title);
            break;
        case CALIBRATION_STEP_ZEROING:
        case CALIBRATION_STEP_FILL:
            charge_mode_weight_text(cal.weight, view->figure, sizeof(view->figure));
            break;
        case CALIBRATION_STEP_KEEP:
            charge_mode_weight_text(cal.capacity, view->text, sizeof(view->text));
            break;
        case CALIBRATION_STEP_RUNNING:
            snprintf(view->figure, sizeof(view->figure), "%d", cal.progress);
            snprintf(view->unit, sizeof(view->unit), "%%");
            snprintf(view->text, sizeof(view->text), "%s", cal.line);
            break;
        case CALIBRATION_STEP_PAUSED:
            snprintf(view->text, sizeof(view->text), "%s", cal.line);
            break;
        case CALIBRATION_STEP_RESULT:
            view_result(view, &cal);
            break;
        case CALIBRATION_STEP_FAILED:
            snprintf(view->text, sizeof(view->text), "%s", cal.failure);
            break;
        default:
            break;
    }
}


// The next word of a console line into word (up to room), and where the line goes on after it
static const char *console_word(const char *line, char *word, size_t room) {
    while (*line == ' ') {
        line += 1;
    }
    size_t len = strcspn(line, " ");
    snprintf(word, room, "%.*s", (int) (len < room ? len : room - 1), line);
    return line + len;
}


bool calibration_console(const char *args, char *reply, size_t reply_size) {
    char word[16];
    const char *rest = console_word(args, word, sizeof(word));
    if (word[0] == '\0') {
        calibration_status_t now;
        calibration_get_status(&now);
        const char *part = calibration_part_name(now.part);
        const char *step = calibration_step_name(now.step);
        snprintf(reply, reply_size, "@ok calibrate state=%s part=%s step=%s progress=%d weight=%.3f line=\"%s\" "
                 "failure=\"%s\"", now.state, part != NULL ? part : "none", step != NULL ? step : "none",
                 now.progress, (double) now.weight, now.line, now.failure);
        return true;
    }
    calibration_part_t part = calibration_part_from_name(word);
    if (part != CALIBRATION_PART_NONE) {
        char given[8];
        console_word(rest, given, sizeof(given));
        int profile = given[0] != '\0' ? atoi(given) : -1;
        // As the API refuses it: a powder named must be one there is
        if (given[0] != '\0' && profile_get(profile >= 0 ? (uint16_t) profile : 0xFFFFu) == NULL) {
            snprintf(reply, reply_size, "@err out_of_range calibrate %s: no such powder profile", word);
            return false;
        }
        calibration_start_result_t started = calibration_request_start(part, profile, ACTIVITY_BY_CONSOLE);
        snprintf(reply, reply_size, started == CALIBRATION_START_OK ? "@ok calibrate %s" :
                 (started == CALIBRATION_START_DRIVER_FAULT ? "@err driver_fault calibrate %s" :
                  (started == CALIBRATION_START_NO_SCALE ? "@err no_scale calibrate %s" :
                   (started == CALIBRATION_START_NO_STORAGE ? "@err no_storage calibrate %s" :
                    "@err busy calibrate %s"))), word);
        return started == CALIBRATION_START_OK;
    }
    if (strcmp(word, "answer") == 0) {
        char given[16];
        console_word(rest, given, sizeof(given));
        calibration_answer_result_t result = calibration_answer(given, ACTIVITY_BY_CONSOLE);
        snprintf(reply, reply_size, result == CALIBRATION_ANSWER_OK ? "@ok calibrate answer %s" :
                 (result == CALIBRATION_ANSWER_NO_JOB ? "@err not_running calibrate answer %s" :
                  "@err not_now calibrate answer %s"), given);
        return result == CALIBRATION_ANSWER_OK;
    }
    if (strcmp(word, "pour") == 0) {
        char *end;
        float turns = strtof(rest, &end);
        bool ok = end != rest && turns >= -CALIBRATION_POUR_MOST_TURNS && turns <= CALIBRATION_POUR_MOST_TURNS &&
                  calibration_pour(turns);
        snprintf(reply, reply_size, ok ? "@ok calibrate pour %.2f" : "@err not_filling calibrate pour",
                 (double) turns);
        return ok;
    }
    if (strcmp(word, "save") == 0) {
        char why[128];
        bool ok = calibration_save(ACTIVITY_BY_CONSOLE, why, sizeof(why));
        if (!ok && why[0] != '\0') {
            snprintf(reply, reply_size, "@err not_kept calibrate save: %s", why);
        }
        else {
            snprintf(reply, reply_size, ok ? "@ok calibrate save" : "@err not_now calibrate save");
        }
        return ok;
    }
    if (strcmp(word, "stop") == 0) {
        bool stopped = activity_request_stop(ACTIVITY_CALIBRATION, ACTIVITY_BY_CONSOLE);
        snprintf(reply, reply_size, "@ok calibrate stop stopped=%d", stopped ? 1 : 0);
        return true;
    }
    snprintf(reply, reply_size, "@err usage calibrate [cup|scale|powder|answer <word>|pour <turns>|save|stop]");
    return false;
}
