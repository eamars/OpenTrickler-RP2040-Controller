#ifndef ACTIVITY_H_
#define ACTIVITY_H_
/*
 * What the unit is doing (ADR-003, gates 3 and 4): the job that runs, one at a time, and whether a throw is under
 * way, from the start of its zeroing to its verdict (api_v1.md, `in_throw`). Each is marked under one lock, which a
 * settings write also holds while it checks and writes: so no throw starts half way through a write, and no write
 * is checked against a job that has just started.
 *
 * A job is started from outside the menu (the API, the console) by a request the menu takes when it next looks, and
 * stopped by a request its mode takes where it reads the reset button. Neither waits for the other task, and a stop
 * goes through no queue that could be full: it never fails (api_v1.md).
 */
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    ACTIVITY_NONE = 0,
    ACTIVITY_CHARGE,
    ACTIVITY_CLEANUP,
    ACTIVITY_VIEW,              // never set since ADR-010: kept so the API's v1 names stay as they were
    ACTIVITY_UPDATE,            // a firmware update (ADR-004): an image written into the free slot
    ACTIVITY_CALIBRATION,       // ADR-009 step 1: a part of the calibration (calibration.c)
    ACTIVITY_GATE_WALK,         // ADR-020, gate 4: the servo gate set up by watching it (gate_walk.c)
} activity_t;

/*
 * The unit's state (ADR-019), worked out from what holds the unit, never set: busy while a job runs; attended while a
 * person did something at the unit or over the network, or a job ended, within the attended time; idle otherwise.
 * Nothing of it is stored: a start is attended. Each part follows it: the scale's asks (gate 1), the LEDs (gate 2)
 */
typedef enum {
    ACTIVITY_UNIT_BUSY = 0,
    ACTIVITY_UNIT_ATTENDED,
    ACTIVITY_UNIT_IDLE,
} activity_unit_t;

// The attended time at the start: idle once this long has passed with nothing marked (ADR-019), until the LEDs hand in
// the person's setting (activity_set_attended_ms)
#define ACTIVITY_ATTENDED_MS (5u * 60u * 1000u)

// Who asked for a start or a stop (api_v1.md, the events' `by`)
typedef enum {
    ACTIVITY_BY_BUTTON = 0,
    ACTIVITY_BY_API,
    ACTIVITY_BY_CONSOLE,
    ACTIVITY_BY_UNIT,           // the unit itself: a fault, a cleanup's time run out
} activity_by_t;

// A start the menu has not taken in this long is dropped, so it never starts a job later
#define ACTIVITY_REQUEST_MAX_MS 1500

/*
 * The screen, as the jobs see it (ADR-006, gate 6): whoever shows the unit's pages and takes a start asked from
 * outside. The UI hands these over at its start, so no job names a screen. With none handed over nothing is woken,
 * and no start is taken.
 */
typedef struct {
    void (*wake)(void);             // something it shows has changed: look now, not at its next wake. From any task
    bool (*takes_starts)(void);     // it is at its pages, where a start asked is taken; false while a job's screen
                                    // or a person's own view is open
} activity_screen_t;

#ifdef __cplusplus
extern "C" {
#endif

// Before any task that marks or locks
void activity_init(void);

// The UI, once, before its task runs: the screen's two calls. The struct is kept by its address
void activity_set_screen(const activity_screen_t *screen);
// Any task: the screen looks now (a start asked, a job's step or its end)
void activity_wake_screen(void);
// Whether the screen would take a start now. A job's start refuses when it would not (busy)
bool activity_screen_takes_starts(void);

// Held for a check and a write; never across a wait for anything but the lock
void activity_lock(void);
void activity_unlock(void);
// The lock if it is free within that many ms; false when it is not
bool activity_try_lock(unsigned wait_ms);

/*
 * A start asked from outside the menu: refused (false) when a job runs or another start is asked already. The
 * caller wakes the screen (activity_wake_screen()); the menu takes the request with activity_take_start().
 */
bool activity_request_start(activity_t job, activity_by_t by);
// The menu: a start asked and still fresh, taken (once); false when there is none
bool activity_take_start(activity_t *job);
// The menu, after the mode it ran returns: a request its mode did not begin (a driver not OK) is done with
void activity_clear_start(void);
// Whether a start is asked and to come (`starting`)
bool activity_start_pending(activity_t *job);

// The job's start and end, by its mode. Its `by` is the request's when the menu took one, else the button's
void activity_job_begin(activity_t job);
void activity_job_end(void);
activity_by_t activity_job_by(void);

/*
 * A stop asked from outside: true when there was something to stop (the job, if `job` is ACTIVITY_NONE or matches,
 * or a start not yet taken). The mode takes it where it reads the reset button (activity_take_stop()).
 */
bool activity_request_stop(activity_t job, activity_by_t by);
bool activity_take_stop(activity_by_t *by);

// The throw's: its zeroing's start, and its verdict or the charge's end. Each may be said twice
void activity_throw_begin(void);
void activity_throw_end(void);

activity_t activity_get(void);
// A job runs: the charge, a cleanup, an update. A view is none; since ADR-010 nothing sets it (a job takes the
// screen from any page), and it stays a name of the API's v1
bool activity_job_runs(void);
// Whether an activity is a job (a view is not)
bool activity_is_job(activity_t activity);
bool activity_in_throw(void);
// "none", "charge", "purge", "view", "update", "calibration": the API's names (api_v1.md, `activity`)
const char *activity_name(activity_t activity);
// "button", "api", "console", "unit"
const char *activity_by_name(activity_by_t by);

/*
 * A person did something (ADR-019): a turn or a press at the unit, a write over the network that the server took, or
 * a fault the unit found by itself. From any task, an interrupt's excepted: a tick count written, no lock, no queue
 */
void activity_attend(void);
activity_unit_t activity_unit(void);
// The attended time, the person's setting (ADR-019, gate 2): 0, never idle
void activity_set_attended_ms(uint32_t ms);
// "busy", "attended", "idle"
const char *activity_unit_name(activity_unit_t unit);

#ifdef __cplusplus
}
#endif

#endif  // ACTIVITY_H_
