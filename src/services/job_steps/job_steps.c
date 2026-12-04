#include <stdio.h>
#include <string.h>

#include "job_steps.h"

static const job_desc_t *jobs[JOB_STEPS_MAX];
static size_t job_count = 0;


bool job_steps_register(const job_desc_t *job) {
    if (job == NULL || job_count == JOB_STEPS_MAX || job_steps_of(job->activity) != NULL) {
        return false;
    }
    jobs[job_count++] = job;
    return true;
}


const job_desc_t *job_steps_of(activity_t activity) {
    for (size_t idx = 0; idx < job_count; idx += 1) {
        if (jobs[idx]->activity == activity) {
            return jobs[idx];
        }
    }
    return NULL;
}


const job_desc_t *job_steps_at(size_t idx) {
    return idx < job_count ? jobs[idx] : NULL;
}


bool job_steps_has_steps(const job_desc_t *job) {
    return job != NULL && job->flow_count > 0 && job->view != NULL;
}


const job_step_t *job_steps_find(const job_flow_t *flow, const char *name) {
    if (flow == NULL || name == NULL) {
        return NULL;
    }
    for (uint8_t idx = 0; idx < flow->count; idx += 1) {
        if (strcmp(flow->steps[idx]->name, name) == 0) {
            return flow->steps[idx];
        }
    }
    return NULL;
}


const job_flow_t *job_steps_flow(const job_desc_t *job, const char *name) {
    if (job == NULL || name == NULL) {
        return NULL;
    }
    for (uint8_t idx = 0; idx < job->flow_count; idx += 1) {
        if (strcmp(job->flows[idx]->name, name) == 0) {
            return job->flows[idx];
        }
    }
    return NULL;
}


bool job_steps_line(const job_step_t *step, int idx, const char *text, char *out, size_t room) {
    if (step == NULL || idx < 0 || idx >= JOB_STEP_LINES || step->lines[idx] == NULL) {
        return false;
    }
    const char *line = step->lines[idx];
    const char *at = strstr(line, "%s");
    if (at == NULL) {
        snprintf(out, room, "%s", line);
    }
    else {
        snprintf(out, room, "%.*s%s%s", (int) (at - line), line, text != NULL ? text : "", at + 2);
    }
    return true;
}


bool job_steps_is_answer(const job_step_t *step, const char *word) {
    if (step == NULL || word == NULL) {
        return false;
    }
    for (const job_choice_t *choice = step->choices; choice != NULL && choice->label != NULL; choice += 1) {
        if (strcmp(choice->answer, word) == 0) {
            return true;
        }
    }
    return step->answer != NULL && strcmp(step->answer, word) == 0;
}


const char *job_steps_title(const job_view_t *view) {
    return view->step != NULL && view->step->title != NULL ? view->step->title : view->title;
}
