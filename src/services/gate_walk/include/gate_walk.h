#ifndef GATE_WALK_H_
#define GATE_WALK_H_
/*
 * The servo gate set up by watching it (ADR-020, gate 4): a job of the gate's. The servos let go, the gate set half
 * open by hand; its first pulse at the middle of each shutter's stored ends; each of the four ends found with that
 * shutter alone moving, a little at a time, and kept where the person stops it; the gate tried at its speeds; one
 * Save. It holds nothing of its own: each end kept is written into settings/gate, live, the speeds are that
 * resource's own fields, Save is its save, and a way out puts back what the walk found at its start, the servos let go
 * where they are (the stored ends may be the wrong plugs': driving back to them could push a shutter into its stop).
 *
 * Its steps are described once (job_steps.h, gate_walk_steps.c): the menu, the API and the web draw them. The start-up
 * registers it only where the build carries a gate.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "activity.h"
#include "job_steps.h"

// The walk's job, as the menu, the API and the web read it
extern const job_desc_t gate_walk_job;

#define GATE_WALK_DETENT 0.5f           // a detent, and the slider's step: 0.5 % of the servo's travel, 11 us
#define GATE_WALK_TRY_ROUNDS 3          // the gate opened and closed this many times at the speeds' step
#define GATE_WALK_TRY_HOLD_MS 500       // and rested this long at each end, so each move is seen

typedef enum {
    GATE_WALK_START_OK = 0,
    GATE_WALK_START_BUSY,               // a job runs, or a start is asked
    GATE_WALK_START_OFF,                // the gate is not fitted (settings/gate's enable)
    GATE_WALK_START_NO_STORAGE,         // what it sets could not be stored
} gate_walk_start_result_t;

// What the API, the console and the screen read
typedef struct {
    bool running;
    bool starting;                      // its start asked, not yet taken by the job task
    const char *part;                   // "walk"; NULL when idle
    const char *step;                   // its step's name; NULL at none
    activity_by_t by;                   // who started it
    float position[2];                  // each shutter's position now; NAN while let go
    uint8_t end;                        // at an end's step: which, 0 to 3 (shutter 0 closed, open, shutter 1's)
    uint8_t trying;                     // the try's round, 1 to GATE_WALK_TRY_ROUNDS; 0 while not trying
} gate_walk_status_t;

#ifdef __cplusplus
extern "C" {
#endif

// The job task's run (jobs_register); its answer and its view (job_desc_t's)
uint8_t gate_walk_job_run(void);
job_answer_result_t gate_walk_job_answer(const char *word, activity_by_t by, char *why, size_t room);
void gate_walk_view(job_view_t *view);

// A start from the screen, the API or the console: the walk ("walk", or NULL)
gate_walk_start_result_t gate_walk_request_start(const char *part, activity_by_t by);

// At an end's step: the shutter moved by detents from where it is (never added to a move under way: a knob turned
// faster than the shutter follows is dropped), or toward a position (the web's slider). False at any other step
bool gate_walk_move_steps(int steps);
bool gate_walk_move_to(float position);
bool gate_walk_turn(bool forward);      // job_desc_t's turn: a detent

void gate_walk_get_status(gate_walk_status_t *status);

#ifdef __cplusplus
}
#endif

#endif  // GATE_WALK_H_
