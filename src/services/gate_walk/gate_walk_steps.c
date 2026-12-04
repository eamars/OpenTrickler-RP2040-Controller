/*
 * The gate's steps, described once (ADR-020, gates 4 and 5; job_steps.h), as drawn on gate 1's mock-ups
 * (tools/ui_mock/gate_12864.py): the walk's and the plugs' check's, what the menu, the API and the web say at each.
 * Nothing of the chip or the RTOS: the PC build checks them (tests/host/job_steps_test.c).
 */
#include <stddef.h>

#include "gate_walk.h"

// The servos let go first: the gate set half open by hand, so its first pulse barely moves it
#define BY_HAND_STEP(step_title) {                                                                                \
    .name = "by_hand", .kind = JOB_STEP_ASK, .title = step_title, .lines = {"Set the gate half open", "by hand first"}, \
    .out = "Cancel", .key = "Continue", .answer = "continue",                                                       \
    .help = "The servos are let go. Its first pulse is the middle of each shutter's ends.",                         \
}
static const job_step_t step_by_hand = BY_HAND_STEP(NULL);

#define END_STEP(step_name, step_title, step_line) {                                                              \
    .name = step_name, .kind = JOB_STEP_ADJUST, .title = step_title, .lines = {step_line}, .out = "Cancel",          \
    .key = "Keep", .answer = "keep", .out_asks = true, .range_min = 0.0f, .range_max = 100.0f,                      \
    .range_step = GATE_WALK_DETENT,                                                                                  \
}
// Each end with its shutter alone moving, kept where the person stops it
static const job_step_t step_shutter0_close = END_STEP("shutter0_close", "Shutter 0 closed", "Turn until it just closes");
static const job_step_t step_shutter0_open = END_STEP("shutter0_open", "Shutter 0 open", "Turn until fully open");
static const job_step_t step_shutter1_close = END_STEP("shutter1_close", "Shutter 1 closed", "Turn until it just closes");
static const job_step_t step_shutter1_open = END_STEP("shutter1_open", "Shutter 1 open", "Turn until fully open");

// The gate tried at the settings' own speeds, set in their rows; one Save stores the whole record
static const char *const speed_fields[] = {"close_speed_per_s", "open_speed_per_s", NULL};
static const job_step_t step_speeds = {
    .name = "speeds", .kind = JOB_STEP_CONTROL, .out = "Cancel", .key = "Save", .answer = "save", .out_asks = true,
    .action = "Try it", .action_answer = "try", .path = "settings/gate", .fields = speed_fields,
    .help = "It opens and closes three times at these speeds.",
};

static const job_step_t *const walk_steps[] = {
    &step_by_hand, &step_shutter0_close, &step_shutter0_open, &step_shutter1_close, &step_shutter1_open, &step_speeds,
};

// --- The plugs' check (gate 5): both shutters a little toward their closed ends, never near a stop; the person says
// which way they went

#define CHECK_TITLE "Check plugs"
static const job_step_t step_check_by_hand = BY_HAND_STEP(CHECK_TITLE);

static const job_step_t step_check_moving = {
    .name = "moving", .kind = JOB_STEP_ASK, .title = CHECK_TITLE, .lines = {"Watch the gate", "It closes a little"},
    .out = "Stop", .help = "Both shutters move slowly a little way toward their closed ends, then are let go.",
};

static const job_choice_t which_choices[] = {
    {.label = "Both closed", .answer = "closed"},
    {.label = "Both opened", .answer = "opened"},
    {.label = "Not both the same", .answer = "differ"},
    {.label = NULL},
};
static const job_step_t step_check_which = {
    .name = "which", .kind = JOB_STEP_CHOOSE, .title = "Which way?", .out = "Cancel", .choices = which_choices,
    .help = "The way each shutter went, a moment ago.",
};

static const job_step_t step_check_match = {
    .name = "match", .kind = JOB_STEP_ASK, .title = CHECK_TITLE, .lines = {"The plugs match", "the ends stored"},
    .key = "Done", .answer = "done",
};

static const job_step_t step_check_swapped = {
    .name = "swapped", .kind = JOB_STEP_ASK, .title = CHECK_TITLE,
    .lines = {"The plugs are swapped", "Swap the stored ends?"}, .out = "Cancel", .key = "Swap", .answer = "swap",
    .out_first = true,
    .help = "Each shutter's two ends are given to the other, stored at once; then it is checked again.",
};

static const job_step_t step_check_differ = {
    .name = "differ", .kind = JOB_STEP_ASK, .title = CHECK_TITLE,
    .lines = {"The ends do not match", "Set it up by watching"}, .out = "Cancel", .key = "Set up", .answer = "set_up",
    .help = "A shutter's ends do not match its servo, or a servo did not move. Setting it up finds all four ends.",
};

static const job_step_t *const check_steps[] = {
    &step_check_by_hand, &step_check_moving, &step_check_which, &step_check_match, &step_check_swapped,
    &step_check_differ,
};

#define FLOW(part, list) {.name = part, .steps = list, .count = sizeof(list) / sizeof(list[0])}
static const job_flow_t walk_flow = FLOW("walk", walk_steps);
static const job_flow_t check_flow = FLOW("check", check_steps);

static const job_flow_t *const flows[] = {&walk_flow, &check_flow};

const job_desc_t gate_walk_job = {
    .activity = ACTIVITY_GATE_WALK, .title = "Servo gate", .word = "Setting up the gate", .path = "/api/v1/gate/walk",
    .flows = flows, .flow_count = sizeof(flows) / sizeof(flows[0]), .discard = "Discard what you set?",
    .view = gate_walk_view, .answer = gate_walk_job_answer, .turn = gate_walk_turn,
};
