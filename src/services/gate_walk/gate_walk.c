/*
 * The servo gate set up by watching it (ADR-020, gate 4; gate_walk.h). It runs in the job task, as the calibration
 * does: it waits for the person's answers, given from the screen's task, the API's or the console's, and moves only
 * what the person asks. A shutter is moved by the gate's own follow (gate.h): a detent or a slider never snaps it.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "activity.h"
#include "eeprom.h"
#include "events.h"
#include "gate.h"
#include "gate_walk.h"
#include "jobs.h"
#include "settings.h"

#define WALK_POLL_MS 50
#define WALK_SETTINGS "settings/gate"

// The steps by their index in the walk's flow (gate_walk_steps.c): the hand, the four ends, the speeds
#define STEP_BY_HAND 0
#define STEP_END_FIRST 1
#define STEP_SPEEDS 5
#define STEP_NONE 0xFF
#define ENDS 4

static const char *const step_names[] = {"by_hand", "shutter0_close", "shutter0_open", "shutter1_close",
                                         "shutter1_open", "speeds"};

// The settings the walk may write, as their names are: the four ends, then the two speeds
static const char *const written[] = {"shutter0_close_position", "shutter0_open_position", "shutter1_close_position",
                                      "shutter1_open_position", "close_speed_per_s", "open_speed_per_s"};
#define WRITTEN (sizeof(written) / sizeof(written[0]))

typedef enum {
    ANSWER_NONE = 0,
    ANSWER_CONTINUE,
    ANSWER_KEEP,
    ANSWER_TRY,
    ANSWER_SAVE,
} answer_t;

// The job's state, read by the API, the console and the screen under the activity's lock
static volatile bool running = false;
static volatile uint8_t step = STEP_NONE;
static volatile uint8_t trying = 0;
static activity_by_t started_by = ACTIVITY_BY_BUTTON;
static volatile answer_t answer_given = ANSWER_NONE;
static volatile activity_by_t answer_by = ACTIVITY_BY_BUTTON;

// What the walk found at its start, put back exactly by any way out but Save
static uint8_t found[SETTINGS_STRUCT_MAX];
static bool found_kept = false;

// How it ended
static activity_by_t end_by = ACTIVITY_BY_UNIT;
static event_reason_t end_reason = EVENT_REASON_FINISHED;
static bool ending = false;


static void walk_log(event_kind_t kind, activity_by_t by, event_reason_t reason) {
    event_t event = {.source = EVENT_SOURCE_GATE_WALK, .kind = (uint8_t) kind, .by = (uint8_t) by,
                     .reason = (uint8_t) reason, .text = "walk"};
    events_add(&event);
}


static void set_step(uint8_t to) {
    activity_lock();
    step = to;
    answer_given = ANSWER_NONE;
    activity_unlock();
    activity_wake_screen();
}


// A stop asked: the job ends. True when it is to end
static bool walk_should_end(void) {
    activity_by_t by;
    if (!ending && activity_take_stop(&by)) {
        end_by = by;
        end_reason = EVENT_REASON_STOPPED;
        ending = true;
    }
    return ending;
}


// The answer taken, or ANSWER_NONE when the job is to end; a wait of ms at most when ms is not 0
static answer_t wait_answer(uint32_t ms) {
    uint32_t waited = 0;
    while (!walk_should_end()) {
        activity_lock();
        answer_t given = answer_given;
        answer_given = ANSWER_NONE;
        activity_unlock();
        if (given != ANSWER_NONE) {
            return given;
        }
        if (ms != 0 && waited >= ms) {
            break;
        }
        jobs_wait(WALK_POLL_MS);
        waited += WALK_POLL_MS;
    }
    return ANSWER_NONE;
}


static float setting_number(const char *name) {
    char text[16];
    return settings_read_text(WALK_SETTINGS, name, text, sizeof(text)) ? strtof(text, NULL) : NAN;
}


// A rest at an end of a try, cut short by a Save or a stop: true when one came
static bool try_rest(uint32_t ms) {
    for (uint32_t waited = 0; waited < ms; waited += WALK_POLL_MS) {
        activity_lock();
        bool save = answer_given == ANSWER_SAVE;
        activity_unlock();
        if (save || walk_should_end()) {
            return true;
        }
        jobs_wait(WALK_POLL_MS);
    }
    return false;
}


// The gate opened and closed GATE_WALK_TRY_ROUNDS times at the settings' speeds, resting at each end, ending closed.
// An answer given meanwhile is kept for the speeds' wait; a Try again starts the rounds again; a Save or a stop ends
// them at the next rest, the gate closed first (a try always ends closed), so neither waits out the rounds
static void try_gate(void) {
    for (uint8_t round = 1; round <= GATE_WALK_TRY_ROUNDS && !walk_should_end(); round += 1) {
        activity_lock();
        trying = round;
        activity_unlock();
        activity_wake_screen();
        gate_set_ratio(GATE_RATIO_OPEN, true);
        bool cut = try_rest(GATE_WALK_TRY_HOLD_MS);
        gate_set_ratio(GATE_RATIO_CLOSED, true);
        if (cut || try_rest(GATE_WALK_TRY_HOLD_MS)) {
            break;
        }
        activity_lock();
        bool again = answer_given == ANSWER_TRY;
        if (again) {
            answer_given = ANSWER_NONE;
            round = 0;
        }
        activity_unlock();
    }
    activity_lock();
    trying = 0;
    activity_unlock();
    activity_wake_screen();
}


// The ends, then the speeds: false when it ended before its Save
static bool walk(void) {
    if (wait_answer(0) != ANSWER_CONTINUE) {
        return false;
    }
    // The first pulse: each shutter at the middle of its own stored ends, the gate's half open
    float middle[GATE_SHUTTERS];
    for (unsigned int shutter = 0; shutter < GATE_SHUTTERS; shutter += 1) {
        middle[shutter] = (setting_number(written[shutter * 2]) + setting_number(written[shutter * 2 + 1])) / 2.0f;
    }
    gate_place(middle[0], middle[1]);
    for (uint8_t end = 0; end < ENDS; end += 1) {
        set_step(STEP_END_FIRST + end);
        if (wait_answer(0) != ANSWER_KEEP) {
            return false;
        }
        // Kept where the shutter is, never where it was asked, with no margin; it stops there
        unsigned int shutter = end / 2;
        float at = gate_shutter_at(shutter);
        if (!isfinite(at)) {
            return false;
        }
        gate_move_shutter(shutter, at);
        char text[16];
        snprintf(text, sizeof(text), "%.1f", (double) at);
        const char *why = settings_write_by(WALK_SETTINGS, written[end], text, answer_by);
        if (why != NULL) {
            printf("Gate walk: %s not kept: %s\n", written[end], why);
            return false;
        }
    }
    set_step(STEP_SPEEDS);
    try_gate();
    while (true) {
        answer_t given = wait_answer(0);
        if (given == ANSWER_TRY) {
            try_gate();
        }
        else {
            return given == ANSWER_SAVE;        // stored by the answer itself (gate_walk_job_answer)
        }
    }
}


uint8_t gate_walk_job_run(void) {
    activity_lock();
    running = true;
    step = STEP_BY_HAND;
    trying = 0;
    answer_given = ANSWER_NONE;
    activity_unlock();
    activity_job_begin(ACTIVITY_GATE_WALK);
    started_by = activity_job_by();
    end_by = ACTIVITY_BY_UNIT;
    end_reason = EVENT_REASON_FINISHED;
    ending = false;
    walk_log(EVENT_STARTED, started_by, EVENT_REASON_NONE);
    found_kept = settings_copy(WALK_SETTINGS, found, sizeof(found));
    // The servos let go: the person sets the gate half open by hand
    gate_let_go();
    activity_wake_screen();

    if (walk()) {
        walk_log(EVENT_STORED, answer_by, EVENT_REASON_NONE);
    }
    else {
        // What the walk wrote put back as it found it, live; the servos let go where they are
        const char *why = found_kept ? settings_put_back_by(WALK_SETTINGS, found, written, WRITTEN, end_by) :
                                       "no copy was taken";
        if (why != NULL) {
            printf("Gate walk: what it wrote not put back: %s\n", why);
        }
        gate_let_go();
    }
    walk_log(EVENT_STOPPED, end_by, end_reason);
    activity_lock();
    running = false;
    step = STEP_NONE;
    trying = 0;
    activity_unlock();
    activity_job_end();
    return JOBS_EXIT_MAIN_MENU;
}


gate_walk_start_result_t gate_walk_request_start(const char *part, activity_by_t by) {
    (void) part;
    activity_t asked_before;
    if (activity_get() != ACTIVITY_NONE || activity_start_pending(&asked_before) || !activity_screen_takes_starts()) {
        return GATE_WALK_START_BUSY;
    }
    if (!gate_enabled()) {
        return GATE_WALK_START_OFF;
    }
    if (!eeprom_reachable()) {
        return GATE_WALK_START_NO_STORAGE;
    }
    if (!activity_request_start(ACTIVITY_GATE_WALK, by)) {
        return GATE_WALK_START_BUSY;
    }
    activity_wake_screen();
    return GATE_WALK_START_OK;
}


static const job_step_t *step_at(uint8_t idx) {
    if (idx >= sizeof(step_names) / sizeof(step_names[0])) {
        return NULL;
    }
    return job_steps_find(job_steps_flow(&gate_walk_job, "walk"), step_names[idx]);
}


job_answer_result_t gate_walk_job_answer(const char *word, activity_by_t by, char *why, size_t room) {
    why[0] = '\0';
    activity_lock();
    bool run = running;
    uint8_t now = step;
    activity_unlock();
    if (!run) {
        return JOB_ANSWER_NO_JOB;
    }
    const job_step_t *at = step_at(now);
    bool action = at != NULL && at->action_answer != NULL && word != NULL && strcmp(at->action_answer, word) == 0;
    if (!action && !job_steps_is_answer(at, word)) {
        return JOB_ANSWER_NOT_NOW;
    }
    answer_t answer = now == STEP_BY_HAND ? ANSWER_CONTINUE : (now == STEP_SPEEDS ? (action ? ANSWER_TRY : ANSWER_SAVE) :
                                                                ANSWER_KEEP);
    if (answer == ANSWER_SAVE) {
        // The settings' own save, here so its refusal is the answer's
        const char *refused = settings_store_by(WALK_SETTINGS, by);
        if (refused != NULL) {
            snprintf(why, room, "%s", refused);
            return JOB_ANSWER_REFUSED;
        }
    }
    job_answer_result_t result = JOB_ANSWER_NOT_NOW;
    activity_lock();
    if (running && step == now) {
        answer_given = answer;
        answer_by = by;
        result = JOB_ANSWER_OK;
    }
    activity_unlock();
    if (result == JOB_ANSWER_OK) {
        jobs_wake();
    }
    return result;
}


// The shutter of the end being set, or -1 at any other step
static int end_shutter(void) {
    activity_lock();
    int shutter = running && step >= STEP_END_FIRST && step < STEP_END_FIRST + ENDS ? (step - STEP_END_FIRST) / 2 : -1;
    activity_unlock();
    return shutter;
}


bool gate_walk_move_steps(int steps) {
    int shutter = end_shutter();
    if (shutter < 0) {
        return false;
    }
    float at = gate_shutter_at((unsigned int) shutter);
    if (!isfinite(at)) {
        return false;
    }
    float to = fminf(GATE_POSITION_MAX, fmaxf(GATE_POSITION_MIN, at + (float) steps * GATE_WALK_DETENT));
    gate_move_shutter((unsigned int) shutter, to);
    return true;
}


bool gate_walk_move_to(float position) {
    int shutter = end_shutter();
    if (shutter < 0 || !isfinite(position)) {
        return false;
    }
    gate_move_shutter((unsigned int) shutter, fminf(GATE_POSITION_MAX, fmaxf(GATE_POSITION_MIN, position)));
    return true;
}


bool gate_walk_turn(bool forward) {
    return gate_walk_move_steps(forward ? 1 : -1);
}


void gate_walk_view(job_view_t *view) {
    memset(view, 0, sizeof(*view));
    view->of = -1;
    snprintf(view->title, sizeof(view->title), "%s", gate_walk_job.title);
    activity_lock();
    bool run = running;
    uint8_t now = step;
    uint8_t round = trying;
    activity_unlock();
    if (!run) {
        return;
    }
    view->part = "walk";
    view->step = step_at(now);
    if (now >= STEP_END_FIRST && now < STEP_END_FIRST + ENDS) {
        float at = gate_shutter_at((unsigned int) (now - STEP_END_FIRST) / 2);
        if (isfinite(at)) {
            snprintf(view->figure, sizeof(view->figure), "%.1f", (double) at);
        }
        snprintf(view->unit, sizeof(view->unit), "%%");
    }
    else if (now == STEP_SPEEDS && round > 0) {
        snprintf(view->text, sizeof(view->text), "%u of %u", (unsigned int) round, (unsigned int) GATE_WALK_TRY_ROUNDS);
    }
}


void gate_walk_get_status(gate_walk_status_t *status) {
    activity_lock();
    status->running = running;
    activity_t asked;
    status->starting = !running && activity_start_pending(&asked) && asked == ACTIVITY_GATE_WALK;
    uint8_t now = step;
    status->trying = trying;
    status->by = started_by;
    activity_unlock();
    status->part = status->running ? "walk" : NULL;
    status->step = status->running && now < sizeof(step_names) / sizeof(step_names[0]) ? step_names[now] : NULL;
    status->end = now >= STEP_END_FIRST && now < STEP_END_FIRST + ENDS ? (uint8_t) (now - STEP_END_FIRST) : 0;
    for (unsigned int shutter = 0; shutter < GATE_SHUTTERS; shutter += 1) {
        status->position[shutter] = status->running ? gate_shutter_at(shutter) : NAN;
    }
}
