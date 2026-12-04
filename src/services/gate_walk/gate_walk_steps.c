/*
 * The walk's steps, described once (ADR-020, gate 4; job_steps.h), as drawn on gate 1's mock-ups
 * (tools/ui_mock/gate_12864.py): what the menu, the API and the web say at each. Nothing of the chip or the RTOS: the
 * PC build checks them (tests/host/job_steps_test.c).
 */
#include <stddef.h>

#include "gate_walk.h"

// The servos let go first: the gate set half open by hand, so its first pulse barely moves it
static const job_step_t step_by_hand = {
    .name = "by_hand", .kind = JOB_STEP_ASK, .lines = {"Set the gate half open", "by hand first"},
    .out = "Cancel", .key = "Continue", .answer = "continue",
    .help = "The servos are let go. Its first pulse is the middle of each shutter's ends.",
};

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

#define FLOW(part, list) {.name = part, .steps = list, .count = sizeof(list) / sizeof(list[0])}
static const job_flow_t walk_flow = FLOW("walk", walk_steps);

static const job_flow_t *const flows[] = {&walk_flow};

const job_desc_t gate_walk_job = {
    .activity = ACTIVITY_GATE_WALK, .title = "Servo gate", .word = "Setting up the gate", .path = "/api/v1/gate/walk",
    .flows = flows, .flow_count = sizeof(flows) / sizeof(flows[0]), .discard = "Discard what you set?",
    .view = gate_walk_view, .answer = gate_walk_job_answer, .turn = gate_walk_turn,
};
