/*
 * A job's steps (ADR-020, gates 3 and 4): the calibration's and the gate walk's tables checked whole, as the screen,
 * the API and the web read them (job_steps.h): each part with its steps, each step named once in its part, each key
 * with its answer, each step that waits for the person with one, a question with a line, a result or a way out that
 * asks with the job's discard question, an adjust with its turn, a control with its action and its settings. With
 * --json, the jobs' descriptions as JSON by their activity's name: the stand-in's copy (tests/web_test_steps.json),
 * which host_test.py compares with it, so the stand-in says the unit's words.
 */
#include <stdio.h>
#include <string.h>

#include "calibration.h"
#include "gate_walk.h"

// The three calls the calibration's description names, which run on the unit: never called here
void calibration_view(job_view_t *view) {
    memset(view, 0, sizeof(*view));
}


job_answer_result_t calibration_job_answer(const char *word, activity_by_t by, char *why, size_t room) {
    (void) word;
    (void) by;
    snprintf(why, room, "%s", "");
    return JOB_ANSWER_NO_JOB;
}


bool calibration_pour_detent(bool forward) {
    (void) forward;
    return false;
}


// And the walk's three
void gate_walk_view(job_view_t *view) {
    memset(view, 0, sizeof(*view));
}


job_answer_result_t gate_walk_job_answer(const char *word, activity_by_t by, char *why, size_t room) {
    (void) word;
    (void) by;
    snprintf(why, room, "%s", "");
    return JOB_ANSWER_NO_JOB;
}


bool gate_walk_turn(bool forward) {
    (void) forward;
    return false;
}


static bool job_steps_check(const job_desc_t *job, char *why, size_t room) {
    if (job == NULL || job->title == NULL || job->word == NULL || job->path == NULL) {
        snprintf(why, room, "a job without its title, word or path");
        return false;
    }
    if (job->flow_count > 0 && (job->view == NULL || job->answer == NULL)) {
        snprintf(why, room, "%s: steps without a view or an answer", job->title);
        return false;
    }
    bool asks = false;
    bool has_adjust = false;
    for (uint8_t flow_idx = 0; flow_idx < job->flow_count; flow_idx += 1) {
        const job_flow_t *flow = job->flows[flow_idx];
        if (flow->name == NULL || flow->count == 0) {
            snprintf(why, room, "%s: a part without its name or steps", job->title);
            return false;
        }
        for (uint8_t idx = 0; idx < flow->count; idx += 1) {
            const job_step_t *step = flow->steps[idx];
            if (step->name == NULL) {
                snprintf(why, room, "%s, %s: a step without its name", job->title, flow->name);
                return false;
            }
            for (uint8_t other = 0; other < idx; other += 1) {
                if (strcmp(flow->steps[other]->name, step->name) == 0) {
                    snprintf(why, room, "%s, %s: step %s twice", job->title, flow->name, step->name);
                    return false;
                }
            }
            if ((step->key == NULL) != (step->answer == NULL)) {
                snprintf(why, room, "%s, %s, %s: a key without its answer", job->title, flow->name, step->name);
                return false;
            }
            // A step a person must answer to go on, and the two that are answered by their kind
            if ((step->kind == JOB_STEP_ADJUST || step->kind == JOB_STEP_RESULT) && step->key == NULL) {
                snprintf(why, room, "%s, %s, %s: no answer", job->title, flow->name, step->name);
                return false;
            }
            if (step->kind == JOB_STEP_ASK && step->lines[0] == NULL) {
                snprintf(why, room, "%s, %s, %s: a question with no line", job->title, flow->name, step->name);
                return false;
            }
            if (step->kind != JOB_STEP_ASK && step->kind != JOB_STEP_WAIT && step->kind != JOB_STEP_ADJUST &&
                step->kind != JOB_STEP_RESULT && step->kind != JOB_STEP_CONTROL && step->kind != JOB_STEP_CHOOSE) {
                snprintf(why, room, "%s, %s, %s: no such kind", job->title, flow->name, step->name);
                return false;
            }
            // A control: its action with its answer, and a settings resource's fields
            if (step->kind == JOB_STEP_CONTROL &&
                (step->action == NULL || step->action_answer == NULL || step->path == NULL || step->fields == NULL ||
                 step->fields[0] == NULL || step->key == NULL)) {
                snprintf(why, room, "%s, %s, %s: a control without its action, settings or answer", job->title,
                         flow->name, step->name);
                return false;
            }
            // A choice: two rows at least, each with its answer, and no key of its own
            if (step->kind == JOB_STEP_CHOOSE) {
                int rows = 0;
                for (const job_choice_t *choice = step->choices; choice != NULL && choice->label != NULL; choice += 1) {
                    if (choice->answer == NULL || choice->answer[0] == '\0') {
                        snprintf(why, room, "%s, %s, %s: a choice without its answer", job->title, flow->name,
                                 step->name);
                        return false;
                    }
                    rows += 1;
                }
                if (rows < 2 || step->key != NULL) {
                    snprintf(why, room, "%s, %s, %s: a choice of fewer than two rows, or with a key", job->title,
                             flow->name, step->name);
                    return false;
                }
            }
            if (step->range_step > 0.0f && (step->kind != JOB_STEP_ADJUST || !(step->range_max > step->range_min))) {
                snprintf(why, room, "%s, %s, %s: a range off an adjust, or empty", job->title, flow->name, step->name);
                return false;
            }
            asks = asks || step->kind == JOB_STEP_RESULT || step->out_asks;
            has_adjust = has_adjust || step->kind == JOB_STEP_ADJUST;
        }
    }
    if (asks && job->discard == NULL) {
        snprintf(why, room, "%s: a result or a way out that asks, with no discard question", job->title);
        return false;
    }
    if (has_adjust && job->turn == NULL) {
        snprintf(why, room, "%s: an adjust with no turn", job->title);
        return false;
    }
    why[0] = '\0';
    return true;
}


// A text as a JSON string, or null
static void json_text(const char *text) {
    if (text == NULL) {
        printf("null");
        return;
    }
    putchar('"');
    for (const char *at = text; *at != '\0'; at += 1) {
        if (*at == '"' || *at == '\\') {
            putchar('\\');
        }
        putchar(*at);
    }
    putchar('"');
}


static void json_job(const job_desc_t *job) {
    static const char *const kinds[] = {"ask", "wait", "adjust", "result", "control", "choose"};
    printf("{\"title\": ");
    json_text(job->title);
    printf(", \"word\": ");
    json_text(job->word);
    printf(", \"path\": ");
    json_text(job->path);
    printf(", \"discard\": ");
    json_text(job->discard);
    printf(", \"flows\": [");
    for (uint8_t flow_idx = 0; flow_idx < job->flow_count; flow_idx += 1) {
        const job_flow_t *flow = job->flows[flow_idx];
        printf("%s\n  {\"name\": ", flow_idx > 0 ? "," : "");
        json_text(flow->name);
        printf(", \"steps\": [");
        for (uint8_t idx = 0; idx < flow->count; idx += 1) {
            const job_step_t *step = flow->steps[idx];
            printf("%s\n    {\"name\": ", idx > 0 ? "," : "");
            json_text(step->name);
            printf(", \"kind\": \"%s\", \"title\": ", kinds[step->kind]);
            json_text(step->title);
            printf(", \"lines\": [");
            for (int line = 0; line < JOB_STEP_LINES && step->lines[line] != NULL; line += 1) {
                printf("%s", line > 0 ? ", " : "");
                json_text(step->lines[line]);
            }
            printf("], \"out\": ");
            json_text(step->out);
            printf(", \"key\": ");
            json_text(step->key);
            printf(", \"answer\": ");
            json_text(step->answer);
            printf(", \"help\": ");
            json_text(step->help);
            printf(", \"out_asks\": %s", step->out_asks ? "true" : "false");
            if (step->range_step > 0.0f) {
                printf(", \"range\": {\"min\": %g, \"max\": %g, \"step\": %g}", (double) step->range_min,
                       (double) step->range_max, (double) step->range_step);
            }
            else {
                printf(", \"range\": null");
            }
            printf(", \"action\": ");
            json_text(step->action);
            printf(", \"action_answer\": ");
            json_text(step->action_answer);
            printf(", \"path\": ");
            json_text(step->path);
            printf(", \"fields\": [");
            for (int field = 0; step->fields != NULL && step->fields[field] != NULL; field += 1) {
                printf("%s", field > 0 ? ", " : "");
                json_text(step->fields[field]);
            }
            printf("], \"choices\": [");
            for (const job_choice_t *choice = step->choices; choice != NULL && choice->label != NULL; choice += 1) {
                printf("%s{\"label\": ", choice == step->choices ? "" : ", ");
                json_text(choice->label);
                printf(", \"answer\": ");
                json_text(choice->answer);
                printf("}");
            }
            printf("]}");
        }
        printf("]}");
    }
    printf("]}");
}


int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--json") == 0) {
        printf("{\"calibration\": ");
        json_job(&calibration_job);
        printf(",\n\"gate_walk\": ");
        json_job(&gate_walk_job);
        printf("}\n");
        return 0;
    }
    char why[160];
    const job_desc_t *const jobs[] = {&calibration_job, &gate_walk_job};
    for (size_t idx = 0; idx < sizeof(jobs) / sizeof(jobs[0]); idx += 1) {
        if (!job_steps_check(jobs[idx], why, sizeof(why))) {
            printf("job_steps_test: FAIL %s\n", why);
            return 1;
        }
    }
    // A broken table is found: a key with no answer
    static const job_step_t broken = {.name = "x", .kind = JOB_STEP_ASK, .lines = {"a"}, .key = "OK"};
    static const job_step_t *const steps[] = {&broken};
    static const job_flow_t flow = {.name = "x", .steps = steps, .count = 1};
    static const job_flow_t *const flows[] = {&flow};
    job_desc_t probe = calibration_job;
    probe.flows = flows;
    probe.flow_count = 1;
    if (job_steps_check(&probe, why, sizeof(why))) {
        printf("job_steps_test: FAIL a key with no answer was not found\n");
        return 1;
    }
    printf("job_steps_test: PASS the calibration's %u parts and the gate walk's %u checked, a broken table found "
           "(%s)\n", (unsigned) calibration_job.flow_count, (unsigned) gate_walk_job.flow_count, why);
    return 0;
}
