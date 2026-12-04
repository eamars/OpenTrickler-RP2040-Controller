/*
 * The servo gate set up by watching it (ADR-020, gates 4 and 5; gate_walk.h). It runs in the job task, as the
 * calibration does: it waits for the person's answers, given from the screen's task, the API's or the console's, and
 * moves only what the person asks. A shutter is moved by the gate's own follow (gate.h): a detent or a slider never
 * snaps it. Two parts: the walk, which finds the four ends and the speeds, and the plugs' check, which finds in a few
 * seconds whether the servos are plugged as the stored ends say, and swaps the ends when they are not.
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

// The parts, by their flow's index in gate_walk_job (gate_walk_steps.c)
#define PART_WALK 0
#define PART_CHECK 1

// The walk's steps by their index in its flow: the hand, the four ends, the speeds
#define STEP_BY_HAND 0
#define STEP_END_FIRST 1
#define STEP_SPEEDS 5
#define STEP_NONE 0xFF
#define ENDS 4

// The check's: the hand, the move, which way, and the three ends of it
#define CHECK_BY_HAND 0
#define CHECK_MOVING 1
#define CHECK_WHICH 2
#define CHECK_MATCH 3
#define CHECK_SWAPPED 4
#define CHECK_DIFFER 5

// The check's move: from the middle of each shutter's ends a quarter of the way to its closed end, never near a
// stop, at the walk's follow; but taking a second at least, so a small gate's move is seen; held a moment before the
// servos are let go
#define CHECK_TOWARD_CLOSED 0.25f
#define CHECK_MOVE_LEAST_MS 1000
#define CHECK_HOLD_MS 500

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
    ANSWER_CLOSED,
    ANSWER_OPENED,
    ANSWER_DIFFER,
    ANSWER_DONE,
    ANSWER_SWAP,
    ANSWER_SET_UP,
} answer_t;

// Each answer by the word the step sends
static const struct {
    const char *word;
    answer_t answer;
} answer_words[] = {
    {"continue", ANSWER_CONTINUE}, {"keep", ANSWER_KEEP}, {"try", ANSWER_TRY}, {"save", ANSWER_SAVE},
    {"closed", ANSWER_CLOSED}, {"opened", ANSWER_OPENED}, {"differ", ANSWER_DIFFER}, {"done", ANSWER_DONE},
    {"swap", ANSWER_SWAP}, {"set_up", ANSWER_SET_UP},
};

// The job's state, read by the API, the console and the screen under the activity's lock
static volatile bool running = false;
static volatile uint8_t part = PART_WALK;
static volatile uint8_t step = STEP_NONE;
static volatile uint8_t trying = 0;
static uint8_t asked_part = PART_WALK;
static activity_by_t started_by = ACTIVITY_BY_BUTTON;
static volatile answer_t answer_given = ANSWER_NONE;
static volatile activity_by_t answer_by = ACTIVITY_BY_BUTTON;
// Each step shown counted, and the one whose store (a Save, a Swap) was taken: one store a step, however many answers
// come before the job moves on (two clients, a double tap). While one is storing, a stop waits: the store's answer is
// taken first, so a walk stored is never also put back
static uint32_t step_count = 0;
static uint32_t stored_at_step = 0;
static bool storing = false;

// What the walk found at its start, put back exactly by any way out but Save
// The gate's record is some 32 bytes; its room is the record's, not every resource's most (SETTINGS_STRUCT_MAX):
// the Pico W's RAM had 96 bytes left with that (ADR-020, gate 5). A record grown past it is refused at the walk's start
#define FOUND_ROOM 64
static uint8_t found[FOUND_ROOM];
static bool found_kept = false;

// How it ended
static activity_by_t end_by = ACTIVITY_BY_UNIT;
static event_reason_t end_reason = EVENT_REASON_FINISHED;
static bool ending = false;


static const job_step_t *step_of(uint8_t in_part, uint8_t idx) {
    const job_flow_t *flow = in_part < gate_walk_job.flow_count ? gate_walk_job.flows[in_part] : NULL;
    return flow != NULL && idx < flow->count ? flow->steps[idx] : NULL;
}


static void walk_log(event_kind_t kind, activity_by_t by, event_reason_t reason) {
    event_t event = {.source = EVENT_SOURCE_GATE_WALK, .kind = (uint8_t) kind, .by = (uint8_t) by,
                     .reason = (uint8_t) reason, .text = gate_walk_job.flows[part]->name};
    events_add(&event);
}


static void set_step(uint8_t in_part, uint8_t to) {
    activity_lock();
    part = in_part;
    step = to;
    step_count += 1;
    answer_given = ANSWER_NONE;
    activity_unlock();
    activity_wake_screen();
}


// A stop asked: the job ends. True when it is to end. Not taken while an answer stores (the lock is recursive)
static bool walk_should_end(void) {
    activity_by_t by;
    activity_lock();
    if (!ending && !storing && activity_take_stop(&by)) {
        end_by = by;
        end_reason = EVENT_REASON_STOPPED;
        ending = true;
    }
    bool ends = ending;
    activity_unlock();
    return ends;
}


// The answer taken, or ANSWER_NONE when the job is to end. An answer given is taken before a stop: a Save stored by
// its answer is a walk kept, never one put back as discarded
static answer_t wait_answer(void) {
    while (true) {
        activity_lock();
        answer_t given = answer_given;
        answer_given = ANSWER_NONE;
        activity_unlock();
        if (given != ANSWER_NONE) {
            return given;
        }
        if (walk_should_end()) {
            return ANSWER_NONE;
        }
        jobs_wait(WALK_POLL_MS);
    }
}


// A wait of ms, cut short by a stop: false when it was
static bool wait_unless_stopped(uint32_t ms) {
    for (uint32_t waited = 0; waited < ms; waited += WALK_POLL_MS) {
        if (walk_should_end()) {
            return false;
        }
        jobs_wait(WALK_POLL_MS);
    }
    return !walk_should_end();
}


static float setting_number(const char *name) {
    char text[16];
    return settings_read_text(WALK_SETTINGS, name, text, sizeof(text)) ? strtof(text, NULL) : NAN;
}


// Each shutter at the middle of its own stored ends: the gate's half open, the first pulse of both parts
static void place_middles(float middle[GATE_SHUTTERS]) {
    for (unsigned int shutter = 0; shutter < GATE_SHUTTERS; shutter += 1) {
        middle[shutter] = (setting_number(written[shutter * 2]) + setting_number(written[shutter * 2 + 1])) / 2.0f;
    }
    gate_place(middle[0], middle[1]);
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


// The ends, then the speeds: false when it ended before its Save. The servos are let go and the gate set by hand
// first, unless the check has just had it so (from_check)
static bool walk(bool from_check) {
    set_step(PART_WALK, STEP_BY_HAND);
    if (from_check) {
        gate_let_go();
    }
    if (wait_answer() != ANSWER_CONTINUE) {
        return false;
    }
    float middle[GATE_SHUTTERS];
    place_middles(middle);
    for (uint8_t end = 0; end < ENDS; end += 1) {
        set_step(PART_WALK, STEP_END_FIRST + end);
        if (wait_answer() != ANSWER_KEEP) {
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
    set_step(PART_WALK, STEP_SPEEDS);
    try_gate();
    while (true) {
        answer_t given = wait_answer();
        if (given == ANSWER_TRY) {
            try_gate();
        }
        else {
            return given == ANSWER_SAVE;        // stored by the answer itself (gate_walk_job_answer)
        }
    }
}


// Both shutters from the middle a little toward their closed ends together, slowly, then held a moment and let go:
// false when stopped
static bool check_move(const float middle[GATE_SHUTTERS]) {
    float toward[GATE_SHUTTERS];
    float farthest = 0.0f;
    for (unsigned int shutter = 0; shutter < GATE_SHUTTERS; shutter += 1) {
        float closed = setting_number(written[shutter * 2]);
        toward[shutter] = (closed - middle[shutter]) * CHECK_TOWARD_CLOSED;
        farthest = fmaxf(farthest, fabsf(toward[shutter]));
    }
    uint32_t move_ms = (uint32_t) (farthest / GATE_FOLLOW_PER_S * 1000.0f);
    move_ms = move_ms < CHECK_MOVE_LEAST_MS ? CHECK_MOVE_LEAST_MS : move_ms;
    for (uint32_t at_ms = WALK_POLL_MS; at_ms <= move_ms; at_ms += WALK_POLL_MS) {
        float share = (float) at_ms / (float) move_ms;
        gate_place(middle[0] + toward[0] * share, middle[1] + toward[1] * share);
        if (!wait_unless_stopped(WALK_POLL_MS)) {
            return false;
        }
    }
    gate_place(middle[0] + toward[0], middle[1] + toward[1]);
    bool held = wait_unless_stopped(CHECK_HOLD_MS);
    gate_let_go();
    return held;
}


// The plugs' check: true when the person goes on into the walk (the ends do not match). A swap is stored by its
// answer, then checked again
static bool check(void) {
    while (true) {
        set_step(PART_CHECK, CHECK_BY_HAND);
        gate_let_go();
        if (wait_answer() != ANSWER_CONTINUE) {
            return false;
        }
        set_step(PART_CHECK, CHECK_MOVING);
        float middle[GATE_SHUTTERS];
        place_middles(middle);
        if (!check_move(middle)) {
            return false;
        }
        set_step(PART_CHECK, CHECK_WHICH);
        answer_t which = wait_answer();
        if (which == ANSWER_CLOSED) {
            set_step(PART_CHECK, CHECK_MATCH);
            wait_answer();
            return false;
        }
        if (which == ANSWER_DIFFER) {
            set_step(PART_CHECK, CHECK_DIFFER);
            return wait_answer() == ANSWER_SET_UP;
        }
        if (which != ANSWER_OPENED) {
            return false;
        }
        set_step(PART_CHECK, CHECK_SWAPPED);
        if (wait_answer() != ANSWER_SWAP) {
            return false;
        }
        walk_log(EVENT_STORED, answer_by, EVENT_REASON_NONE);
    }
}


uint8_t gate_walk_job_run(void) {
    activity_lock();
    running = true;
    part = asked_part;
    step = asked_part == PART_CHECK ? CHECK_BY_HAND : STEP_BY_HAND;
    step_count += 1;
    trying = 0;
    answer_given = ANSWER_NONE;
    ending = false;
    activity_unlock();
    activity_job_begin(ACTIVITY_GATE_WALK);
    started_by = activity_job_by();
    end_by = ACTIVITY_BY_UNIT;
    end_reason = EVENT_REASON_FINISHED;
    walk_log(EVENT_STARTED, started_by, EVENT_REASON_NONE);
    // The servos let go: the person sets the gate half open by hand
    gate_let_go();
    activity_wake_screen();

    bool to_walk = asked_part == PART_WALK;
    bool from_check = false;
    if (!to_walk) {
        to_walk = check();
        from_check = to_walk;
    }
    if (to_walk) {
        // What the walk found, taken as it begins: a swap the check stored is kept by the walk's way out
        found_kept = settings_copy(WALK_SETTINGS, found, sizeof(found));
        if (!found_kept) {
            // Nothing could be put back: no walk. A firmware's own mistake, said where its developer reads
            printf("Gate walk: the gate's settings were not copied: its record outgrew %u bytes\n", FOUND_ROOM);
            end_reason = EVENT_REASON_FAILED;
        }
        else if (walk(from_check)) {
            walk_log(EVENT_STORED, answer_by, EVENT_REASON_NONE);
        }
        else {
            // What the walk wrote put back as it found it, live; the servos let go where they are
            const char *why = settings_put_back_by(WALK_SETTINGS, found, written, WRITTEN, end_by);
            if (why != NULL) {
                printf("Gate walk: what it wrote not put back: %s\n", why);
            }
        }
    }
    gate_let_go();
    walk_log(EVENT_STOPPED, end_by, end_reason);
    activity_lock();
    running = false;
    step = STEP_NONE;
    trying = 0;
    activity_unlock();
    activity_job_end();
    return JOBS_EXIT_MAIN_MENU;
}


gate_walk_start_result_t gate_walk_request_start(const char *part_name, activity_by_t by) {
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
    // The part set with the request, under the lock the menu takes a start under: a start that lost to another's
    // never writes over the part of the one taken
    uint8_t asked = part_name != NULL && strcmp(part_name, gate_walk_job.flows[PART_CHECK]->name) == 0 ? PART_CHECK :
                                                                                                       PART_WALK;
    activity_lock();
    bool taken = activity_request_start(ACTIVITY_GATE_WALK, by);
    if (taken) {
        asked_part = asked;
    }
    activity_unlock();
    return taken ? GATE_WALK_START_OK : GATE_WALK_START_BUSY;
}


// The two shutters' stored ends exchanged, byte for byte, and stored: a swapped plug's whole remedy, the servos and
// their mounting unchanged. NULL, or why it was refused. Its copy is the walk's room: a swap is the check's, answered
// before any walk of the same job takes its copy (the Pico W has no RAM for a second)
static const char *swap_ends(activity_by_t by) {
    uint8_t *ends = found;
    if (!settings_copy(WALK_SETTINGS, ends, sizeof(found))) {
        return "the gate's settings could not be read";
    }
    for (unsigned int end = 0; end < 2; end += 1) {
        const setting_field_t *one = settings_field(WALK_SETTINGS, written[end]);
        const setting_field_t *other = settings_field(WALK_SETTINGS, written[end + 2]);
        if (one == NULL || other == NULL || one->size != other->size || one->size > sizeof(float)) {
            return "the gate's ends are not as this firmware knows them";
        }
        uint8_t held[sizeof(float)];
        memcpy(held, ends + one->offset, one->size);
        memcpy(ends + one->offset, ends + other->offset, one->size);
        memcpy(ends + other->offset, held, one->size);
    }
    const char *why = settings_put_back_by(WALK_SETTINGS, ends, written, ENDS, by);
    return why != NULL ? why : settings_store_by(WALK_SETTINGS, by);
}


job_answer_result_t gate_walk_job_answer(const char *word, activity_by_t by, char *why, size_t room) {
    why[0] = '\0';
    activity_lock();
    bool run = running;
    uint8_t in_part = part;
    uint8_t now = step;
    activity_unlock();
    if (!run) {
        return JOB_ANSWER_NO_JOB;
    }
    const job_step_t *at = step_of(in_part, now);
    bool action = at != NULL && at->action_answer != NULL && word != NULL && strcmp(at->action_answer, word) == 0;
    if (!action && !job_steps_is_answer(at, word)) {
        return JOB_ANSWER_NOT_NOW;
    }
    answer_t answer = ANSWER_NONE;
    for (size_t idx = 0; idx < sizeof(answer_words) / sizeof(answer_words[0]); idx += 1) {
        if (strcmp(answer_words[idx].word, word) == 0) {
            answer = answer_words[idx].answer;
        }
    }
    if (answer == ANSWER_NONE) {
        return JOB_ANSWER_NOT_NOW;
    }
    // A store, here so its refusal is the answer's: the walk's Save, the check's Swap. Claimed under the lock first: a
    // second answer at the same step before the job takes the first stores nothing (a swap swapped back), and none is
    // claimed once the job ends
    bool stores = answer == ANSWER_SAVE || answer == ANSWER_SWAP;
    uint32_t at_step = 0;
    if (stores) {
        activity_lock();
        bool claimed = running && !ending && part == in_part && step == now && !storing &&
                       stored_at_step != step_count;
        if (claimed) {
            storing = true;
            at_step = step_count;
        }
        activity_unlock();
        if (!claimed) {
            return JOB_ANSWER_NOT_NOW;
        }
    }
    const char *refused = answer == ANSWER_SAVE ? settings_store_by(WALK_SETTINGS, by) :
                          (answer == ANSWER_SWAP ? swap_ends(by) : NULL);
    // The store's end and its answer in one section: a stop waits for both, and the job takes the answer first
    job_answer_result_t result = refused != NULL ? JOB_ANSWER_REFUSED : JOB_ANSWER_NOT_NOW;
    activity_lock();
    if (stores) {
        storing = false;
        if (refused == NULL) {
            stored_at_step = at_step;
        }
    }
    if (refused == NULL && running && part == in_part && step == now && (!stores || step_count == at_step)) {
        answer_given = answer;
        answer_by = by;
        result = JOB_ANSWER_OK;
    }
    activity_unlock();
    if (refused != NULL) {
        snprintf(why, room, "%s", refused);
        return result;
    }
    if (result == JOB_ANSWER_OK) {
        jobs_wake();
    }
    return result;
}


// The shutter of the walk's end being set, or -1 at any other step
static int end_shutter(void) {
    activity_lock();
    int shutter = running && part == PART_WALK && step >= STEP_END_FIRST && step < STEP_END_FIRST + ENDS ?
                  (step - STEP_END_FIRST) / 2 : -1;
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
    uint8_t in_part = part;
    uint8_t now = step;
    uint8_t round = trying;
    activity_unlock();
    if (!run) {
        return;
    }
    view->part = gate_walk_job.flows[in_part]->name;
    view->step = step_of(in_part, now);
    if (in_part == PART_WALK && now >= STEP_END_FIRST && now < STEP_END_FIRST + ENDS) {
        float at = gate_shutter_at((unsigned int) (now - STEP_END_FIRST) / 2);
        if (isfinite(at)) {
            snprintf(view->figure, sizeof(view->figure), "%.1f", (double) at);
        }
        snprintf(view->unit, sizeof(view->unit), "%%");
    }
    else if (in_part == PART_WALK && now == STEP_SPEEDS && round > 0) {
        snprintf(view->text, sizeof(view->text), "%u of %u", (unsigned int) round, (unsigned int) GATE_WALK_TRY_ROUNDS);
    }
}


void gate_walk_get_status(gate_walk_status_t *status) {
    activity_lock();
    status->running = running;
    activity_t asked;
    status->starting = !running && activity_start_pending(&asked) && asked == ACTIVITY_GATE_WALK;
    uint8_t in_part = part;
    uint8_t now = step;
    status->trying = trying;
    status->by = started_by;
    activity_unlock();
    const job_step_t *at = status->running ? step_of(in_part, now) : NULL;
    status->part = status->running ? gate_walk_job.flows[in_part]->name : NULL;
    status->step = at != NULL ? at->name : NULL;
    status->end = in_part == PART_WALK && now >= STEP_END_FIRST && now < STEP_END_FIRST + ENDS ?
                  (uint8_t) (now - STEP_END_FIRST) : 0;
    for (unsigned int shutter = 0; shutter < GATE_SHUTTERS; shutter += 1) {
        status->position[shutter] = status->running ? gate_shutter_at(shutter) : NAN;
    }
}
