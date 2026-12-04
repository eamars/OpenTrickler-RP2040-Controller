#ifndef JOB_STEPS_H_
#define JOB_STEPS_H_
/*
 * A job's steps, described once (ADR-020, gate 3), as a setting is: a table in the job's own module that the menu,
 * the API and the web all read. A step is one of four kinds of screen the 12864 already draws, its words as the
 * 12864 shows them, its way out and its answer. What changes within a step (its figure, a value in a line, a
 * result's lines) the job gives in a view, filled by its one function. The menu draws a view as its kind's screen and
 * acts on its keys, the API gives it as `view` and takes its answer, the web draws it in the job's sheet.
 *
 * Every job registers here, with steps or not, so the API's index lists the unit's jobs (its strip on the web).
 * Nothing of it is stored, and it needs nothing of the chip or the RTOS: the PC build checks the tables.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "activity.h"

// The kind of screen a step is drawn as
typedef enum : uint8_t {
    JOB_STEP_ASK = 0,       // a dialog: its title, up to three lines, the way out at the left, the answer at the right
    JOB_STEP_WAIT,          // a job's screen: its title, the figure and its unit, a line under it, the way out
    JOB_STEP_ADJUST,        // a job's screen whose turn acts (the cup's fill): the click its answer; on the screen
                            // its way out is Back, the title's "<"
    JOB_STEP_RESULT,        // notes ending in their button, the answer; Back asks the job's discard question
    JOB_STEP_CONTROL,       // a control (the walk's speeds, ADR-020 gate 4): its action's row (its value the view's
                            // text, its click its action's answer), then the settings' own rows, set in their rows;
                            // the way out at the left, the answer at the right
    JOB_STEP_CHOOSE,        // a list (the plugs' check's "Which way?", ADR-020 gate 5): a row for each choice, a click
                            // its answer; its way out is Back, the title's "<"
} job_step_kind_t;

// A choose step's row: its words and the word its click sends
typedef struct {
    const char *label;                      // NULL past the last
    const char *answer;
} job_choice_t;

#define JOB_STEP_LINES 3
#define JOB_VIEW_TEXT 28        // a line's room, as the 12864's (MENU_TEXT)
#define JOB_VIEW_ROWS 10        // a result's lines, before its note
#define JOB_VIEW_NOTE 80

typedef struct {
    const char *name;                       // the API's name of the step: "cup_on"
    job_step_kind_t kind;
    const char *title;                      // NULL: the view's (the part's: "Cup", a powder's name)
    const char *lines[JOB_STEP_LINES];      // an ask's lines; a wait's or an adjust's line under its figure is the
                                            // first. "%s" is the view's text. NULL past the last
    const char *out;                        // the way out's word ("Cancel", "Stop", "Discard"); NULL: none
    const char *key;                        // the answer's word on its key ("Next"); NULL: the step waits for none
    const char *answer;                     // the word the answer sends ("next"); with key
    const char *help;                       // a sentence the web shows under the lines; NULL: none
    bool out_asks;                          // its way out asks the job's discard question first (a result's always
                                            // does): what the job set is put back on Discard
    bool out_first;                         // the screen opens it on its way out, not its answer: an answer that
                                            // stores at once (the check's Swap), as a dialog that loses something
    // An adjust whose figure a client may set at once (the walk's slider, ADR-020 gate 4): its range and the step of
    // a detent, in the figure's unit. range_step 0: none, the turn alone sets it (the cup's fill)
    float range_min;
    float range_max;
    float range_step;
    // A control's rows: its action ("Try it"), whose click sends action_answer, then the fields of a settings resource
    // (its path as the settings name it, "settings/gate"), NULL past the last
    const char *action;
    const char *action_answer;
    const char *path;
    const char *const *fields;
    // A choose step's rows, each a label and its answer, ending in one whose label is NULL
    const job_choice_t *choices;
} job_step_t;

// A part of a job: its steps, in no order the job must keep (the job says which step it is at)
typedef struct {
    const char *name;                       // the part, as the API names it: "cup"
    const job_step_t *const *steps;
    uint8_t count;
} job_flow_t;

// A step as it is now: what the job fills (job_desc_t's view)
typedef struct {
    const job_step_t *step;                 // NULL: at no step (starting)
    const char *part;                       // its flow's name ("cup"); NULL: none
    int16_t of;                             // what the part is of (a powder's id); -1: nothing
    char title[JOB_VIEW_TEXT];              // the part's title, where the step has none of its own
    char text[JOB_VIEW_NOTE];               // what "%s" in its lines stands for
    char figure[16];                        // a wait's or an adjust's figure, as text ("12.34", "40"); "" for none
    char unit[8];                           // and its unit ("%"); "" for none
    uint8_t row_count;                      // a result's lines: a label and a value, a heading in bold
    char row_label[JOB_VIEW_ROWS][JOB_VIEW_TEXT];
    char row_value[JOB_VIEW_ROWS][JOB_VIEW_TEXT];
    bool row_bold[JOB_VIEW_ROWS];
    char note[JOB_VIEW_NOTE];               // under a result's lines: why an item was not found; "" for none
} job_view_t;

typedef enum {
    JOB_ANSWER_OK = 0,
    JOB_ANSWER_NO_JOB,      // the job does not run
    JOB_ANSWER_NOT_NOW,     // not the answer of the step it is at
    JOB_ANSWER_REFUSED,     // the answer was refused (a setting refused what it keeps): why says so
} job_answer_result_t;

typedef struct {
    activity_t activity;
    const char *title;                      // the job's name to a person: "Calibration"
    const char *word;                       // while it runs, on the web's strip: "Calibrating"
    const char *path;                       // its API: "/api/v1/calibration"
    // A job with steps; the rest NULL for a job without (the charge, a purge, an update)
    const job_flow_t *const *flows;
    uint8_t flow_count;
    const char *discard;                    // a result's Back asks it: "Discard what was found?"
    void (*view)(job_view_t *view);         // the step it is at now, and what changes in it
    // The person's answer: the step's answer word, from the screen, the API or the console. why: a refusal's words
    job_answer_result_t (*answer)(const char *word, activity_by_t by, char *why, size_t room);
    bool (*turn)(bool forward);             // an adjust's detent: right forward, left back
} job_desc_t;

#ifdef __cplusplus
extern "C" {
#endif

// The start-up's wiring: each job, once. False when there is no room (JOB_STEPS_MAX) or it is registered already
#define JOB_STEPS_MAX 6
bool job_steps_register(const job_desc_t *job);

// The job registered for an activity, or NULL; the registered jobs in turn (NULL past the last)
const job_desc_t *job_steps_of(activity_t activity);
const job_desc_t *job_steps_at(size_t idx);

// A job with steps: it describes them
bool job_steps_has_steps(const job_desc_t *job);

// A flow's step of this name, or NULL
const job_step_t *job_steps_find(const job_flow_t *flow, const char *name);

// A job's flow of this name, or NULL
const job_flow_t *job_steps_flow(const job_desc_t *job, const char *name);

// A step's line at idx with the view's text put in for "%s"; false past its last line
bool job_steps_line(const job_step_t *step, int idx, const char *text, char *out, size_t room);

// Whether the word is the step's answer, or one of its choices'
bool job_steps_is_answer(const job_step_t *step, const char *word);

// The view's title: the step's own, else the view's
const char *job_steps_title(const job_view_t *view);

#ifdef __cplusplus
}
#endif

#endif  // JOB_STEPS_H_
