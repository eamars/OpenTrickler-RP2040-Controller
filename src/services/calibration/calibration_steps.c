/*
 * The calibration's steps (ADR-020, gate 3), as the screen says them: each part's flow of steps, their words and keys,
 * read by the menu, the API and the web (job_steps.h). The 12864's line is some 21 characters: a dialog's lines are
 * cut there. Nothing here needs the chip or the RTOS: the PC build checks the tables and gives them to the stand-in
 * (tests/host/job_steps_test.c), with stand-ins for the three calls the job's description names
 */
#include <stddef.h>

#include "calibration.h"

// The empty cup on the scale, as each part asks for it: the cup's first step turns nothing, the others start motors
static const job_step_t step_cup_on_cup = {
    .name = "cup_on", .kind = JOB_STEP_ASK, .lines = {"Put the empty cup", "on the scale"},
    .out = "Cancel", .key = "Next", .answer = "next", .help = "To catch the powder.",
};
static const job_step_t step_cup_on_scale = {
    .name = "cup_on", .kind = JOB_STEP_ASK, .lines = {"Powder in the hopper", "Put the empty cup", "on the scale"},
    .out = "Cancel", .key = "Start", .answer = "next", .help = "Its runs pour the powder.",
};
static const job_step_t step_cup_on_powder = {
    .name = "cup_on", .kind = JOB_STEP_ASK, .lines = {"%s in the hopper", "Put the empty cup", "on the scale"},
    .out = "Cancel", .key = "Start", .answer = "next", .help = "It is the powder calibrated.",
};
static const job_step_t step_zeroing = {
    .name = "zeroing", .kind = JOB_STEP_WAIT, .title = "Zeroing", .out = "Cancel",
};
// The knob turns the coarse tube, a detent a bounded pour; the click is Full (the owner, 2026-11-25)
static const job_step_t step_fill = {
    .name = "fill", .kind = JOB_STEP_ADJUST, .title = "Fill the cup", .lines = {"Rotate to dispense"},
    .out = "Cancel", .key = "It's full", .answer = "full",
};
static const job_step_t step_keep = {
    .name = "keep", .kind = JOB_STEP_ASK, .title = "Cup", .lines = {"It holds %s", "Keep it as its capacity?"},
    .out = "Cancel", .key = "Keep", .answer = "keep", .help = "No pour of a calibration passes it.",
};
static const job_step_t step_empty = {
    .name = "empty", .kind = JOB_STEP_ASK, .title = "Empty the cup", .lines = {"Then put it back", "on the scale"},
    .key = "Done", .answer = "done",
};
static const job_step_t step_running = {
    .name = "running", .kind = JOB_STEP_WAIT, .title = "Calibrating", .lines = {"%s"}, .out = "Stop",
};
// A run would pass the cup's capacity: what it holds, in the run's words
static const job_step_t step_paused = {
    .name = "paused", .kind = JOB_STEP_ASK, .title = "Empty the cup", .lines = {"%s", "Then go on"},
    .out = "Stop", .key = "Go on", .answer = "go_on",
};
static const job_step_t step_result_scale = {
    .name = "result", .kind = JOB_STEP_RESULT, .out = "Discard", .key = "Keep", .answer = "save",
};
static const job_step_t step_result_powder = {
    .name = "result", .kind = JOB_STEP_RESULT, .out = "Discard", .key = "Save", .answer = "save",
};
// Said as a failure, never as something kept (the owner, 2026-11-25: "Its records are kept" read as done)
static const job_step_t step_failed = {
    .name = "failed", .kind = JOB_STEP_ASK, .title = "Not calibrated", .lines = {"%s", "Nothing changed"},
    .key = "OK", .answer = "done",
};

static const job_step_t *const cup_steps[] = {
    &step_cup_on_cup, &step_zeroing, &step_fill, &step_keep, &step_empty, &step_failed,
};
static const job_step_t *const scale_steps[] = {
    &step_cup_on_scale, &step_zeroing, &step_running, &step_paused, &step_result_scale, &step_failed,
};
static const job_step_t *const powder_steps[] = {
    &step_cup_on_powder, &step_zeroing, &step_running, &step_paused, &step_result_powder, &step_failed,
};

#define FLOW(part, list) {.name = part, .steps = list, .count = sizeof(list) / sizeof(list[0])}
static const job_flow_t cup_flow = FLOW("cup", cup_steps);
static const job_flow_t scale_flow = FLOW("scale", scale_steps);
static const job_flow_t powder_flow = FLOW("powder", powder_steps);

static const job_flow_t *const flows[] = {&cup_flow, &scale_flow, &powder_flow};

const job_desc_t calibration_job = {
    .activity = ACTIVITY_CALIBRATION, .title = "Calibration", .word = "Calibrating", .path = "/api/v1/calibration",
    .flows = flows, .flow_count = sizeof(flows) / sizeof(flows[0]), .discard = "Discard what was found?",
    .view = calibration_view, .answer = calibration_job_answer, .turn = calibration_pour_detent,
};
