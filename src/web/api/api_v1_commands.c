/*
 * API v1's commands and the unit's reads (ADR-003, gate 4; api_v1.md): the charge, the cleanup, the stop of either,
 * the event log, the scale and its zero, the gate, the motors, the system with its restart and factory reset, the network.
 * Each command is one entry point to the application, which the console and the menu share, and none waits for
 * another task: a start is a request the menu takes, a stop a request the mode takes (activity.h).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <FreeRTOS.h>
#include <task.h>

#include "chip.h"
#include "rtos_port.h"

#include "activity.h"
#include "api_v1.h"
#include "system_control.h"
#include "calibration.h"
#include "charge_mode.h"
#include "charge_profiles.h"
#include "charge_throws.h"
#include "cleanup_mode.h"
#include "eeprom.h"
#include "unit_id.h"
#include "setup.h"
#include "access_point_mode.h"
#include "events.h"
#include "http_json.h"
#include "http_server.h"
#include "motors.h"
#include "profile.h"
#include "scale.h"
#include "gate.h"
#include "gate_walk.h"
#include "settings.h"
#include "eeprom.h"
#include "update.h"
#include "update_poll.h"
#include "version.h"
#include "wireless.h"


#define API_V1_EVENTS_WAIT_S_MAX 30
#define API_V1_CLEANUP_TIME_S_MIN 1.0f
#define API_V1_CLEANUP_TIME_S_MAX 600.0f
// Over the API a zero while the unit waits for zero puts right only a drift: within this many times the zero test's
// margin (api_v1.md, "A zero over the API")
#define API_V1_ZERO_BAND_MARGINS 5.0f
#define API_V1_RESTART_DELAY_MS 500     // the reply is out before the unit restarts
#define API_V1_ERASE_FAILED_SHOWN_MS 3000   // a failed factory reset said on the screen before the restart
#define ARRAY_COUNT(list) (sizeof(list) / sizeof((list)[0]))


// --- Requests and errors

// The body as a flat object; false with the error sent
static bool api_body(const http_server_request_t *request, http_server_reply_t *reply, http_json_member_t *members,
                     size_t *count) {
    const char *why;
    if (!http_json_parse_object(request->body, request->body_len, members, HTTP_JSON_MEMBERS_MAX, count, &why)) {
        http_server_reply_error(reply, 400, "bad_json", why);
        return false;
    }
    return true;
}


static const http_json_member_t *api_member(const http_json_member_t *members, size_t count, const char *name) {
    for (size_t idx = 0; idx < count; idx += 1) {
        if (http_json_name_is(&members[idx], name)) {
            return &members[idx];
        }
    }
    return NULL;
}


// An error with what it carries beside its code and message: `extra` is JSON members, or NULL
static void api_error(http_server_reply_t *reply, int status, const char *code, const char *field,
                      const char *message, const char *extra) {
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"error\":{\"code\":");
    http_json_string(out, room, &len, code);
    if (field != NULL) {
        http_json_raw(out, room, &len, ",\"field\":");
        http_json_string(out, room, &len, field);
    }
    http_json_raw(out, room, &len, ",\"message\":");
    http_json_string(out, room, &len, message);
    if (extra != NULL) {
        http_json_raw(out, room, &len, ",");
        http_json_raw(out, room, &len, extra);
    }
    http_json_raw(out, room, &len, ",\"see\":\"/api/v1/schema\"}}");    // where to read (ADR-008, gate 2)
    http_server_reply_send(reply, status, "application/json", len);
}


// Fields other than these refused (api_v1.md: unknown fields are refused); false with the error sent
static bool api_only(http_server_reply_t *reply, const http_json_member_t *members, size_t count,
                     const char *const *allowed, size_t allowed_count) {
    for (size_t idx = 0; idx < count; idx += 1) {
        bool known = false;
        for (size_t name = 0; name < allowed_count; name += 1) {
            known = known || http_json_name_is(&members[idx], allowed[name]);
        }
        if (!known) {
            char field[40];
            size_t len = members[idx].name_len < sizeof(field) ? members[idx].name_len : sizeof(field) - 1;
            memcpy(field, members[idx].name, len);
            field[len] = '\0';
            api_error(reply, 400, "unknown_field", field, "no such field here", NULL);
            return false;
        }
    }
    return true;
}


// A text field given as another kind (a number, true, false, null) is refused as such: {"ssid": null} is no network
// named "null". True when it is absent or text; false with 400 wrong_type sent
static bool api_text(http_server_reply_t *reply, const http_json_member_t *member, const char *field) {
    if (member == NULL || member->kind == HTTP_JSON_STRING) {
        return true;
    }
    char message[48];
    snprintf(message, sizeof(message), "%s is text, in quotes", field);
    api_error(reply, 400, "wrong_type", field, message, NULL);
    return false;
}


static const char *update_state_name(update_state_t state);


const char *api_v1_job_state(void) {
    activity_t activity = activity_get();
    if (activity == ACTIVITY_CHARGE) {
        charge_status_t charge;
        charge_mode_get_status(&charge);
        return charge.state;
    }
    if (activity == ACTIVITY_CLEANUP) {
        cleanup_status_t cleanup;
        cleanup_mode_get_status(&cleanup);
        return cleanup.state;
    }
    if (activity == ACTIVITY_UPDATE) {
        update_status_t update;
        update_status(&update);
        return update_state_name(update.state);
    }
    return "idle";
}


// 409 busy, with the activity and the job's state
static void api_busy(http_server_reply_t *reply, const char *message) {
    char extra[96];
    snprintf(extra, sizeof(extra), "\"activity\":\"%s\",\"state\":\"%s\"", activity_name(activity_get()),
             api_v1_job_state());
    api_error(reply, 409, "busy", NULL, message, extra);
}


// A start that needs the scale, with no make in the build for the stored one (ADR-006, gate 9)
static void api_no_scale(http_server_reply_t *reply) {
    api_error(reply, 409, "no_scale", NULL, "the stored make of scale is not in this build: no scale reads", NULL);
}

// A start, or a factory reset, with the settings' EEPROM not answering (ADR-017, gate 1)
static void api_no_storage(http_server_reply_t *reply) {
    api_error(reply, 409, "no_storage", NULL, "the settings' EEPROM does not answer: nothing can be kept", NULL);
}


static void api_driver_fault(http_server_reply_t *reply) {
    char extra[64];
    const char *coarse = motor_driver_get_status_string(SELECT_COARSE_TRICKLER_MOTOR);
    bool coarse_faulted = coarse != NULL && strcmp(coarse, "ok") != 0;
    snprintf(extra, sizeof(extra), "\"motor\":\"%s\",\"fault\":\"%s\"", coarse_faulted ? "coarse" : "fine",
             coarse_faulted ? coarse : motor_driver_get_status_string(SELECT_FINE_TRICKLER_MOTOR));
    const char *fault = motors_get_fault();
    api_error(reply, 409, "driver_fault", NULL, fault != NULL ? fault : "a motor driver is not OK", extra);
}


// The body is {}, or no bytes at all, which is read as {}: a stop sent with no body still stops. False with the
// error sent
static bool api_empty(const http_server_request_t *request, http_server_reply_t *reply) {
    if (request->body_len == 0) {
        return true;
    }
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    return api_body(request, reply, members, &count) && api_only(reply, members, count, NULL, 0);
}


static void api_send(http_server_reply_t *reply, int status, size_t room, size_t len) {
    if (!http_json_fits(room, len)) {
        http_server_reply_error(reply, 500, "failed", "the reply did not fit");
        return;
    }
    http_server_reply_send(reply, status, "application/json", len);
}


// --- The charge

static void write_charge(char *out, size_t room, size_t *len) {
    charge_status_t charge;
    charge_mode_get_status(&charge);
    uint16_t profile = profile_get_selected_idx();
    uint8_t charge_profile = charge_profiles_chosen();
    http_json_raw(out, room, len, "{\"state\":");
    http_json_string(out, room, len, charge.state);
    http_json_raw(out, room, len, ",\"in_throw\":");
    http_json_bool(out, room, len, charge.in_throw);
    http_json_raw(out, room, len, ",\"throw\":");
    http_json_integer(out, room, len, charge.throw_number);
    http_json_raw(out, room, len, ",\"paused\":");
    http_json_bool(out, room, len, charge.paused);
    // The chosen charge profile (ADR-014): the target and the powder below are its own
    http_json_raw(out, room, len, ",\"charge_profile\":");
    http_json_integer(out, room, len, charge_profile);
    http_json_raw(out, room, len, ",\"charge_profile_name\":");
    http_json_string(out, room, len, charge_profiles_get(charge_profile)->name);
    http_json_raw(out, room, len, ",\"target\":");
    if (charge.target > 0.0f) {
        http_json_float(out, room, len, charge.target);
    }
    else {
        http_json_raw(out, room, len, "null");
    }
    http_json_raw(out, room, len, ",\"powder_profile\":");
    http_json_integer(out, room, len, profile);
    http_json_raw(out, room, len, ",\"powder_profile_name\":");
    http_json_string(out, room, len, profile_get_name(profile));
    http_json_raw(out, room, len, ",\"weight\":");
    http_json_number(out, room, len, scale_get_current_measurement(), 6);
    http_json_raw(out, room, len, ",\"elapsed_s\":");
    http_json_number(out, room, len, charge.elapsed_s, 4);
    http_json_raw(out, room, len, ",\"last\":{\"throw\":");
    http_json_integer(out, room, len, charge.last_throw);
    http_json_raw(out, room, len, ",\"result\":");
    http_json_string(out, room, len, events_result_name(charge.last_result));
    http_json_raw(out, room, len, ",\"reason\":");
    http_json_string(out, room, len, events_reason_name(charge.last_reason));
    http_json_raw(out, room, len, ",\"weight\":");
    http_json_number(out, room, len, charge.last_weight, 6);
    http_json_raw(out, room, len, ",\"simulated\":");
    http_json_bool(out, room, len, charge.last_simulated);
    http_json_raw(out, room, len, "},\"event_seq\":");
    http_json_integer(out, room, len, (long) events_latest_seq());
    http_json_raw(out, room, len, "}");
}


static void reply_charge(http_server_reply_t *reply, int status) {
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    write_charge(out, room, &len);
    api_send(reply, status, room, len);
}


static void api_v1_get_charge(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    reply_charge(reply, 200);
}


/*
 * `charge_profile`, `target` and `powder_profile`, as a PATCH and a start carry them, checked; nothing written.
 * *charge_profile is -1 when none is given. False with the error sent
 */
static bool charge_fields(http_server_reply_t *reply, const http_json_member_t *members, size_t count,
                          bool *has_target, float *target, bool *has_profile, uint16_t *profile,
                          int *charge_profile) {
    static const char *const allowed[] = {"target", "powder_profile", "charge_profile"};
    if (!api_only(reply, members, count, allowed, ARRAY_COUNT(allowed))) {
        return false;
    }
    const http_json_member_t *target_member = api_member(members, count, "target");
    const http_json_member_t *profile_member = api_member(members, count, "powder_profile");
    const http_json_member_t *charge_profile_member = api_member(members, count, "charge_profile");
    *has_target = target_member != NULL;
    *has_profile = profile_member != NULL;
    *charge_profile = -1;
    if (charge_profile_member != NULL) {
        double value;
        if (!http_json_number_value(charge_profile_member, &value) || value != floor(value)) {
            api_error(reply, 400, "wrong_type", "charge_profile", "charge_profile is a charge profile's id", NULL);
            return false;
        }
        if (value < 0 || value >= CHARGE_PROFILE_COUNT) {
            api_error(reply, 400, "out_of_range", "charge_profile", "no charge profile has that id", NULL);
            return false;
        }
        *charge_profile = (int) value;
    }
    if (*has_target) {
        double value;
        if (!http_json_number_value(target_member, &value)) {
            api_error(reply, 400, "wrong_type", "target", "target is a number", NULL);
            return false;
        }
        *target = (float) value;
        if (!charge_mode_target_fits(*target)) {
            api_error(reply, 400, "out_of_range", "target",
                      charge_mode_get_stored()->decimal_places == DP_3 ?
                      "a target the menu can show: 0.001 to 99.999, at three decimal places" :
                      "a target the menu can show: 0.01 to 999.99, at two decimal places", NULL);
            return false;
        }
    }
    if (*has_profile) {
        double value;
        if (!http_json_number_value(profile_member, &value) || value != floor(value)) {
            api_error(reply, 400, "wrong_type", "powder_profile", "powder_profile is a profile's id", NULL);
            return false;
        }
        if (value < 0 || value >= MAX_PROFILE_CNT) {
            api_error(reply, 400, "out_of_range", "powder_profile", "no powder profile has that id", NULL);
            return false;
        }
        *profile = (uint16_t) value;
    }
    return true;
}


/*
 * PATCH /api/v1/charge: what the next throw uses; refused while a throw is under way. A charge profile given is
 * chosen; a target or a powder profile is written into the chosen one, the one given beside them where one is
 * (ADR-014). Each is live, stored by POST /api/v1/charge_profiles/save
 */
static void api_v1_patch_charge(const http_server_request_t *request, http_server_reply_t *reply) {
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    bool has_target;
    bool has_profile;
    float target = 0.0f;
    uint16_t profile = 0;
    int charge_profile;
    if (!api_body(request, reply, members, &count) ||
        !charge_fields(reply, members, count, &has_target, &target, &has_profile, &profile, &charge_profile)) {
        return;
    }
    const char *why = NULL;
    activity_lock();
    bool in_throw = activity_in_throw();
    if (!in_throw) {
        if (charge_profile >= 0) {
            why = charge_profiles_choose((uint8_t) charge_profile);
        }
        if (why == NULL && has_target) {
            why = charge_profiles_set_target(target, ACTIVITY_BY_API);
        }
        if (why == NULL && has_profile) {
            why = charge_profiles_set_powder((uint8_t) profile, ACTIVITY_BY_API);
        }
    }
    activity_unlock();
    if (in_throw) {
        api_busy(reply, "the charge's profile, target and powder profile are refused while a throw is under way");
        return;
    }
    if (why != NULL) {
        api_error(reply, 500, "failed", NULL, why, NULL);
        return;
    }
    reply_charge(reply, 200);
}


// POST /api/v1/charge/start: {}, or the charge profile to choose, the target and the powder profile to set first.
// Refused, it changes nothing
static void api_v1_charge_start(const http_server_request_t *request, http_server_reply_t *reply) {
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    bool has_target;
    bool has_profile;
    float target = 0.0f;
    uint16_t profile = 0;
    int charge_profile;
    if (!api_body(request, reply, members, &count) ||
        !charge_fields(reply, members, count, &has_target, &target, &has_profile, &profile, &charge_profile)) {
        return;
    }
    switch (charge_mode_request_start(ACTIVITY_BY_API, has_target ? target : NAN, has_profile ? (int) profile : -1,
                                      charge_profile)) {
        case CHARGE_START_OK:
            reply_charge(reply, 202);
            return;
        case CHARGE_START_DRIVER_FAULT:
            api_driver_fault(reply);
            return;
        case CHARGE_START_NO_TARGET:
            api_error(reply, 400, "no_target", "target", "the charge profile has no target set: give one", NULL);
            return;
        case CHARGE_START_NO_SCALE:
            api_no_scale(reply);
            return;
        case CHARGE_START_NO_STORAGE:
            api_no_storage(reply);
            return;
        default:
            api_busy(reply, "another job runs, a start is asked already, or a person has a screen open at the unit");
            return;
    }
}


// POST /api/v1/charge/stop: never fails; it acknowledges `fault` too
static void api_v1_charge_stop(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    reply_charge(reply, activity_request_stop(ACTIVITY_CHARGE, ACTIVITY_BY_API) ? 202 : 200);
}


// --- The purge

static void write_purge(char *out, size_t room, size_t *len) {
    cleanup_status_t cleanup;
    cleanup_mode_get_status(&cleanup);
    http_json_raw(out, room, len, "{\"state\":");
    http_json_string(out, room, len, cleanup.state);
    http_json_raw(out, room, len, ",\"by\":");
    if (cleanup.by != NULL) {
        http_json_string(out, room, len, cleanup.by);
    }
    else {
        http_json_raw(out, room, len, "null");
    }
    http_json_raw(out, room, len, ",\"speed_rps\":");
    http_json_float(out, room, len, cleanup.speed_rps);
    http_json_raw(out, room, len, ",\"time_left_s\":");
    http_json_number(out, room, len, cleanup.time_left_s, 4);
    http_json_raw(out, room, len, "}");
}


static void reply_purge(http_server_reply_t *reply, int status) {
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    write_purge(out, room, &len);
    api_send(reply, status, room, len);
}


static void api_v1_get_purge(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    reply_purge(reply, 200);
}


// PATCH /api/v1/purge: {"speed_rps": 2.0}, or with "time_s", at most that long
static void api_v1_patch_purge(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"speed_rps", "time_s"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 2)) {
        return;
    }
    const http_json_member_t *speed_member = api_member(members, count, "speed_rps");
    const http_json_member_t *time_member = api_member(members, count, "time_s");
    double speed;
    if (speed_member == NULL || !http_json_number_value(speed_member, &speed)) {
        api_error(reply, 400, "wrong_type", "speed_rps", "speed_rps is a number, and is given", NULL);
        return;
    }
    float time_s = NAN;
    if (time_member != NULL) {
        double value;
        if (!http_json_number_value(time_member, &value)) {
            api_error(reply, 400, "wrong_type", "time_s", "time_s is a number", NULL);
            return;
        }
        if (value < API_V1_CLEANUP_TIME_S_MIN || value > API_V1_CLEANUP_TIME_S_MAX) {
            api_error(reply, 400, "out_of_range", "time_s", "time_s is 1 to 600", "\"min\":1,\"max\":600");
            return;
        }
        time_s = (float) value;
    }
    if (!cleanup_mode_set_speed((float) speed, time_s)) {
        cleanup_status_t cleanup;
        cleanup_mode_get_status(&cleanup);
        api_error(reply, 409, "not_running", NULL, strcmp(cleanup.state, "fault") == 0 ?
                  "the purge ended on a driver's fault: stop it to acknowledge, then start another" :
                  "no purge runs: start one first", NULL);
        return;
    }
    reply_purge(reply, 200);
}


static void api_v1_purge_start(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    switch (cleanup_mode_request_start(ACTIVITY_BY_API)) {
        case CLEANUP_START_OK:
            reply_purge(reply, 202);
            return;
        case CLEANUP_START_DRIVER_FAULT:
            api_driver_fault(reply);
            return;
        default:
            api_busy(reply, "another job runs, a start is asked already, or a person has a screen open at the unit");
            return;
    }
}


static void api_v1_purge_stop(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    reply_purge(reply, activity_request_stop(ACTIVITY_CLEANUP, ACTIVITY_BY_API) ? 202 : 200);
}


// --- The calibration (ADR-009 step 1; calibration.h)

static void write_name_or_null(char *out, size_t room, size_t *len, const char *name) {
    if (name != NULL) {
        http_json_string(out, room, len, name);
    }
    else {
        http_json_raw(out, room, len, "null");
    }
}


// A stored number of the calibration's records: null while never calibrated (held as -1)
static void write_record(char *out, size_t room, size_t *len, float value, float scale) {
    http_json_float(out, room, len, value >= 0.0f ? value * scale : NAN);
}


static void write_lag(char *out, size_t room, size_t *len, int count, const float *flow, const float *lag_s) {
    http_json_raw(out, room, len, "[");
    for (int idx = 0; idx < count; idx += 1) {
        http_json_raw(out, room, len, idx > 0 ? ",{\"flow_per_s\":" : "{\"flow_per_s\":");
        http_json_float(out, room, len, flow[idx]);
        http_json_raw(out, room, len, ",\"ms\":");
        http_json_number(out, room, len, lag_s[idx] * 1000.0f, 4);
        http_json_raw(out, room, len, "}");
    }
    http_json_raw(out, room, len, "]");
}


static void write_calibration(char *out, size_t room, size_t *len) {
    calibration_status_t cal;
    calibration_get_status(&cal);
    http_json_raw(out, room, len, "{\"state\":");
    http_json_string(out, room, len, cal.state);
    http_json_raw(out, room, len, ",\"part\":");
    write_name_or_null(out, room, len, calibration_part_name(cal.part));
    http_json_raw(out, room, len, ",\"profile\":");
    if (cal.profile >= 0) {
        http_json_integer(out, room, len, cal.profile);
        http_json_raw(out, room, len, ",\"profile_name\":");
        http_json_string(out, room, len, profile_get_name((uint16_t) cal.profile));
    }
    else {
        http_json_raw(out, room, len, "null,\"profile_name\":null");
    }
    http_json_raw(out, room, len, ",\"step\":");
    write_name_or_null(out, room, len, calibration_step_name(cal.step));
    http_json_raw(out, room, len, ",\"by\":");
    write_name_or_null(out, room, len, cal.by);
    http_json_raw(out, room, len, ",\"progress\":");
    http_json_integer(out, room, len, cal.progress);
    http_json_raw(out, room, len, ",\"line\":");
    http_json_string(out, room, len, cal.line);
    http_json_raw(out, room, len, ",\"weight\":");
    http_json_float(out, room, len, cal.weight);
    http_json_raw(out, room, len, ",\"pouring\":");
    http_json_bool(out, room, len, cal.pouring);
    http_json_raw(out, room, len, ",\"pour_turns\":");
    http_json_float(out, room, len, cal.pour_turns);
    http_json_raw(out, room, len, ",\"capacity\":");
    http_json_float(out, room, len, cal.capacity);
    // What the part found, at its result step
    http_json_raw(out, room, len, ",\"result\":");
    if (cal.step != CALIBRATION_STEP_RESULT) {
        http_json_raw(out, room, len, "null");
    }
    else if (cal.part == CALIBRATION_PART_SCALE) {
        http_json_raw(out, room, len, "{\"settle_ms\":");
        http_json_number(out, room, len, cal.scale.settle_s * 1000.0f, 4);
        http_json_raw(out, room, len, ",\"lag\":");
        write_lag(out, room, len, cal.scale.lag_count, cal.scale.lag_flow_per_s, cal.scale.lag_s);
        http_json_raw(out, room, len, ",\"step\":");
        http_json_number(out, room, len, cal.scale.step, 6);
        http_json_raw(out, room, len, ",\"rest_sd\":");
        http_json_number(out, room, len, cal.scale.rest_sd, 6);
        http_json_raw(out, room, len, ",\"margin\":");
        http_json_number(out, room, len, calibration_rest_margin(&cal.scale), 6);
        http_json_raw(out, room, len, ",\"elapsed_s\":");
        http_json_number(out, room, len, cal.scale.seconds, 4);
        http_json_raw(out, room, len, ",\"poured\":");
        http_json_number(out, room, len, cal.scale.poured, 4);
        http_json_raw(out, room, len, ",\"failure\":");
        write_name_or_null(out, room, len, cal.scale.failure[0] != '\0' ? cal.scale.failure : NULL);
        http_json_raw(out, room, len, "}");
    }
    else {
        http_json_raw(out, room, len, "{\"fine_min_speed_rps\":");
        http_json_number(out, room, len, cal.fine.least_rps, 4);
        http_json_raw(out, room, len, ",\"coarse_min_speed_rps\":");
        http_json_number(out, room, len, cal.coarse.least_rps, 4);
        http_json_raw(out, room, len, ",\"fine_weight_per_turn\":");
        http_json_number(out, room, len, cal.fine.stream_per_turn, 4);
        http_json_raw(out, room, len, ",\"coarse_weight_per_turn\":");
        http_json_number(out, room, len, cal.coarse.stream_per_turn, 4);
        http_json_raw(out, room, len, ",\"was\":{\"fine_min_speed_rps\":");
        http_json_float(out, room, len, cal.was_fine_rps);
        http_json_raw(out, room, len, ",\"coarse_min_speed_rps\":");
        http_json_float(out, room, len, cal.was_coarse_rps);
        http_json_raw(out, room, len, ",\"fine_weight_per_turn\":");
        http_json_float(out, room, len, cal.was_fine_per_turn);
        http_json_raw(out, room, len, ",\"coarse_weight_per_turn\":");
        http_json_float(out, room, len, cal.was_coarse_per_turn);
        http_json_raw(out, room, len, "},\"elapsed_s\":");
        http_json_number(out, room, len, cal.fine.seconds + cal.coarse.seconds, 4);
        http_json_raw(out, room, len, ",\"poured\":");
        http_json_number(out, room, len, cal.fine.poured + cal.coarse.poured, 4);
        http_json_raw(out, room, len, ",\"failure\":");
        write_name_or_null(out, room, len, cal.fine.failure[0] != '\0' ? cal.fine.failure :
                                           (cal.coarse.failure[0] != '\0' ? cal.coarse.failure : NULL));
        http_json_raw(out, room, len, "}");
    }
    http_json_raw(out, room, len, ",\"failure\":");
    write_name_or_null(out, room, len, cal.failure[0] != '\0' ? cal.failure : NULL);
    // What is kept: the cup's, the scale's, the powder's the charge uses
    const eeprom_charge_mode_data_t *charge = charge_mode_get_stored();
    const eeprom_scale_data_t *scale = scale_get_stored();
    http_json_raw(out, room, len, ",\"records\":{\"cup\":{\"capacity\":");
    write_record(out, room, len, charge->cup_capacity, 1.0f);
    http_json_raw(out, room, len, "},\"scale\":{\"settle_ms\":");
    write_record(out, room, len, scale->settle_ms, 1.0f);
    http_json_raw(out, room, len, ",\"lag\":[");
    bool first = true;
    for (int idx = 0; idx < SCALE_LAG_POINTS; idx += 1) {
        if (scale->lag[idx].flow_per_s < 0.0f || scale->lag[idx].lag_ms < 0.0f) {
            continue;
        }
        http_json_raw(out, room, len, first ? "{\"flow_per_s\":" : ",{\"flow_per_s\":");
        http_json_float(out, room, len, scale->lag[idx].flow_per_s);
        http_json_raw(out, room, len, ",\"ms\":");
        http_json_float(out, room, len, scale->lag[idx].lag_ms);
        http_json_raw(out, room, len, "}");
        first = false;
    }
    uint16_t profile_idx = profile_get_selected_idx();
    const profile_t *profile = profile_get_selected();
    http_json_raw(out, room, len, "]},\"powder\":{\"profile\":");
    http_json_integer(out, room, len, profile_idx);
    http_json_raw(out, room, len, ",\"name\":");
    http_json_string(out, room, len, profile_get_name(profile_idx));
    http_json_raw(out, room, len, ",\"fine_min_speed_rps\":");
    http_json_float(out, room, len, profile->fine_min_flow_speed_rps);
    http_json_raw(out, room, len, ",\"coarse_min_speed_rps\":");
    http_json_float(out, room, len, profile->coarse_min_flow_speed_rps);
    http_json_raw(out, room, len, ",\"fine_weight_per_turn\":");
    http_json_float(out, room, len, profile->fine_weight_per_turn > 0.0f ? profile->fine_weight_per_turn : NAN);
    http_json_raw(out, room, len, ",\"coarse_weight_per_turn\":");
    http_json_float(out, room, len, profile->coarse_weight_per_turn > 0.0f ? profile->coarse_weight_per_turn : NAN);
    http_json_raw(out, room, len, "}}}");
}


static void reply_calibration(http_server_reply_t *reply, int status) {
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    write_calibration(out, room, &len);
    api_send(reply, status, room, len);
}


static void api_v1_get_calibration(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    reply_calibration(reply, 200);
}


// POST /api/v1/calibration/start: {"part": "cup"|"scale"|"powder"}, and for a powder its "profile" (else the
// charge's)
static void api_v1_calibration_start(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"part", "profile"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 2)) {
        return;
    }
    int profile = -1;
    const http_json_member_t *profile_member = api_member(members, count, "profile");
    if (profile_member != NULL) {
        double value;
        if (!http_json_number_value(profile_member, &value) || value != (double) (int) value) {
            api_error(reply, 400, "wrong_type", "profile", "profile is a powder profile's id", NULL);
            return;
        }
        // The range before the cast: 65,536 cast is 0
        if (value < 0 || value >= MAX_PROFILE_CNT || profile_get((uint16_t) value) == NULL) {
            api_error(reply, 400, "out_of_range", "profile", "no such powder profile", NULL);
            return;
        }
        profile = (int) value;
    }
    const http_json_member_t *member = api_member(members, count, "part");
    char name[16] = "";
    if (!api_text(reply, member, "part")) {
        return;
    }
    if (member == NULL || !http_json_string_value(member, name, sizeof(name)) ||
        calibration_part_from_name(name) == CALIBRATION_PART_NONE) {
        api_error(reply, 400, "not_a_choice", "part", "part is cup, scale or powder", NULL);
        return;
    }
    switch (calibration_request_start(calibration_part_from_name(name), profile, ACTIVITY_BY_API)) {
        case CALIBRATION_START_OK:
            reply_calibration(reply, 202);
            return;
        case CALIBRATION_START_DRIVER_FAULT:
            api_driver_fault(reply);
            return;
        case CALIBRATION_START_NO_SCALE:
            api_no_scale(reply);
            return;
        case CALIBRATION_START_NO_STORAGE:
            api_no_storage(reply);
            return;
        default:
            api_busy(reply, "another job runs, a start is asked already, or a person has a screen open at the unit");
            return;
    }
}


/*
 * A job's step as the screen shows it (ADR-020, gate 3; job_steps.h): GET <the job's path>/view, the same for every
 * job with steps. Whether it runs, its part and what the part is of (a powder's id), and the step: its kind, its words
 * with the job's values put in, its keys, and at a result its lines and the job's discard question
 */
static const job_desc_t *api_job_at(const char *path, const char *tail) {
    for (size_t idx = 0; job_steps_at(idx) != NULL; idx += 1) {
        const job_desc_t *job = job_steps_at(idx);
        size_t length = strlen(job->path);
        if (job_steps_has_steps(job) && strncmp(path, job->path, length) == 0 && strcmp(path + length, tail) == 0) {
            return job;
        }
    }
    return NULL;
}


// Words, or null for none or empty
static void write_words_or_null(char *out, size_t room, size_t *len, const char *text) {
    write_name_or_null(out, room, len, text != NULL && text[0] != '\0' ? text : NULL);
}


static void write_job_view(char *out, size_t room, size_t *len, const job_desc_t *job) {
    static const char *const kinds[] = {"ask", "wait", "adjust", "result", "control", "choose"};
    job_view_t view;
    job->view(&view);
    const job_step_t *step = view.step;
    // Running from the start's 202 on: a client following the view sees its start taken, at no step yet
    activity_t asked;
    bool running = activity_get() == job->activity || (activity_start_pending(&asked) && asked == job->activity);
    http_json_raw(out, room, len, "{\"running\":");
    http_json_bool(out, room, len, running);
    http_json_raw(out, room, len, ",\"part\":");
    write_words_or_null(out, room, len, running ? view.part : NULL);
    http_json_raw(out, room, len, ",\"of\":");
    if (running && view.of >= 0) {
        http_json_integer(out, room, len, view.of);
    }
    else {
        http_json_raw(out, room, len, "null");
    }
    http_json_raw(out, room, len, ",\"step\":");
    if (!running || step == NULL) {
        http_json_raw(out, room, len, "null}");
        return;
    }
    http_json_raw(out, room, len, "{\"name\":");
    http_json_string(out, room, len, step->name);
    http_json_raw(out, room, len, ",\"kind\":");
    http_json_string(out, room, len, kinds[step->kind]);
    http_json_raw(out, room, len, ",\"title\":");
    http_json_string(out, room, len, job_steps_title(&view));
    http_json_raw(out, room, len, ",\"lines\":[");
    char line[JOB_VIEW_NOTE];
    for (int idx = 0; job_steps_line(step, idx, view.text, line, sizeof(line)); idx += 1) {
        if (idx > 0) {
            http_json_raw(out, room, len, ",");
        }
        http_json_string(out, room, len, line);
    }
    http_json_raw(out, room, len, "],\"figure\":");
    write_words_or_null(out, room, len, view.figure);
    http_json_raw(out, room, len, ",\"unit\":");
    write_words_or_null(out, room, len, view.unit);
    http_json_raw(out, room, len, ",\"rows\":[");
    for (uint8_t idx = 0; idx < view.row_count; idx += 1) {
        http_json_raw(out, room, len, idx > 0 ? ",{\"label\":" : "{\"label\":");
        http_json_string(out, room, len, view.row_label[idx]);
        http_json_raw(out, room, len, ",\"value\":");
        http_json_string(out, room, len, view.row_value[idx]);
        http_json_raw(out, room, len, ",\"bold\":");
        http_json_bool(out, room, len, view.row_bold[idx]);
        http_json_raw(out, room, len, "}");
    }
    http_json_raw(out, room, len, "],\"note\":");
    write_words_or_null(out, room, len, view.note);
    http_json_raw(out, room, len, ",\"out\":");
    write_words_or_null(out, room, len, step->out);
    http_json_raw(out, room, len, ",\"key\":");
    write_words_or_null(out, room, len, step->key);
    http_json_raw(out, room, len, ",\"answer\":");
    write_words_or_null(out, room, len, step->answer);
    http_json_raw(out, room, len, ",\"help\":");
    write_words_or_null(out, room, len, step->help);
    // An adjust a client may set at once: its range and a detent (the walk's slider)
    http_json_raw(out, room, len, ",\"range\":");
    if (step->range_step > 0.0f) {
        http_json_raw(out, room, len, "{\"min\":");
        http_json_float(out, room, len, step->range_min);
        http_json_raw(out, room, len, ",\"max\":");
        http_json_float(out, room, len, step->range_max);
        http_json_raw(out, room, len, ",\"step\":");
        http_json_float(out, room, len, step->range_step);
        http_json_raw(out, room, len, "}");
    }
    else {
        http_json_raw(out, room, len, "null");
    }
    // A control's action, its value now, and the settings' fields it shows, by their resource's path
    http_json_raw(out, room, len, ",\"action\":");
    if (step->action != NULL) {
        http_json_raw(out, room, len, "{\"label\":");
        http_json_string(out, room, len, step->action);
        http_json_raw(out, room, len, ",\"answer\":");
        http_json_string(out, room, len, step->action_answer);
        http_json_raw(out, room, len, ",\"value\":");
        write_words_or_null(out, room, len, view.text);
        http_json_raw(out, room, len, "}");
    }
    else {
        http_json_raw(out, room, len, "null");
    }
    http_json_raw(out, room, len, ",\"settings\":");
    if (step->path != NULL && step->fields != NULL) {
        http_json_raw(out, room, len, "{\"path\":\"/api/v1/");
        http_json_raw(out, room, len, step->path);
        http_json_raw(out, room, len, "\",\"fields\":[");
        for (int idx = 0; step->fields[idx] != NULL; idx += 1) {
            if (idx > 0) {
                http_json_raw(out, room, len, ",");
            }
            http_json_string(out, room, len, step->fields[idx]);
        }
        http_json_raw(out, room, len, "]}");
    }
    else {
        http_json_raw(out, room, len, "null");
    }
    // A choose step's rows, each its words and the answer it sends
    http_json_raw(out, room, len, ",\"choices\":");
    if (step->choices != NULL) {
        http_json_raw(out, room, len, "[");
        for (const job_choice_t *choice = step->choices; choice->label != NULL; choice += 1) {
            http_json_raw(out, room, len, choice == step->choices ? "{\"label\":" : ",{\"label\":");
            http_json_string(out, room, len, choice->label);
            http_json_raw(out, room, len, ",\"answer\":");
            http_json_string(out, room, len, choice->answer);
            http_json_raw(out, room, len, "}");
        }
        http_json_raw(out, room, len, "]");
    }
    else {
        http_json_raw(out, room, len, "null");
    }
    http_json_raw(out, room, len, ",\"discard\":");
    write_words_or_null(out, room, len, step->kind == JOB_STEP_RESULT || step->out_asks ? job->discard : NULL);
    http_json_raw(out, room, len, "}}");
}


static void api_v1_get_job_view(const http_server_request_t *request, http_server_reply_t *reply) {
    const job_desc_t *job = api_job_at(request->path, "/view");
    if (job == NULL) {
        http_server_reply_error(reply, 404, "not_found", "no such job");
        return;
    }
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    write_job_view(out, room, &len, job);
    api_send(reply, 200, room, len);
}


// Each job's view, at its path: the paths kept until a restart, as every route's
static char job_view_paths[JOB_STEPS_MAX][48];

static bool api_v1_job_routes(void) {
    bool ok = true;
    for (size_t idx = 0; idx < JOB_STEPS_MAX && job_steps_at(idx) != NULL; idx += 1) {
        const job_desc_t *job = job_steps_at(idx);
        if (job_steps_has_steps(job)) {
            snprintf(job_view_paths[idx], sizeof(job_view_paths[idx]), "%s/view", job->path);
            ok = ok && http_server_add_route(HTTP_SERVER_GET, job_view_paths[idx], api_v1_get_job_view);
        }
    }
    return ok;
}


// POST /api/v1/calibration/answer: {"answer": "next"|"full"|"keep"|"done"|"go_on"|"save"}, the step's own answer
// (calibration_steps.c); "save" at the result keeps what was found, as /save
static void api_v1_calibration_answer(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"answer"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 1)) {
        return;
    }
    const http_json_member_t *member = api_member(members, count, "answer");
    char word[16] = "";
    if (!api_text(reply, member, "answer")) {
        return;
    }
    if (member == NULL || !http_json_string_value(member, word, sizeof(word))) {
        api_error(reply, 400, "wrong_type", "answer", "answer is a word, and is given", NULL);
        return;
    }
    char why[128];
    switch (calibration_job.answer(word, ACTIVITY_BY_API, why, sizeof(why))) {
        case JOB_ANSWER_OK:
            reply_calibration(reply, 200);
            return;
        case JOB_ANSWER_NO_JOB:
            api_error(reply, 409, "not_running", NULL, "no calibration runs: start a part first", NULL);
            return;
        case JOB_ANSWER_REFUSED:
            api_error(reply, 409, "not_kept", NULL, why, NULL);
            return;
        default:
            api_error(reply, 409, "not_now", "answer", "not an answer at this step: read step", NULL);
            return;
    }
}


// POST /api/v1/calibration/pour: {"turns": 0.5}, the coarse tube turned at least these turns from now, back below 0
static void api_v1_calibration_pour(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"turns"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 1)) {
        return;
    }
    const http_json_member_t *member = api_member(members, count, "turns");
    double turns;
    if (member == NULL || !http_json_number_value(member, &turns)) {
        api_error(reply, 400, "wrong_type", "turns", "turns are a number", NULL);
        return;
    }
    if (turns == 0.0 || turns < -CALIBRATION_POUR_MOST_TURNS || turns > CALIBRATION_POUR_MOST_TURNS) {
        api_error(reply, 400, "out_of_range", "turns", "not 0, and no more than half a turn either way", NULL);
        return;
    }
    if (!calibration_pour((float) turns)) {
        api_error(reply, 409, "not_filling", NULL, "the cup is not being filled", NULL);
        return;
    }
    reply_calibration(reply, 200);
}


static void api_v1_calibration_save(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    char why[128];
    if (!calibration_save(ACTIVITY_BY_API, why, sizeof(why))) {
        if (why[0] != '\0') {
            api_error(reply, 409, "not_kept", NULL, why, NULL);
        }
        else {
            api_error(reply, 409, "not_now", NULL, "nothing found to keep yet: read step", NULL);
        }
        return;
    }
    reply_calibration(reply, 200);
}


static void api_v1_calibration_stop(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    reply_calibration(reply, activity_request_stop(ACTIVITY_CALIBRATION, ACTIVITY_BY_API) ? 202 : 200);
}


// POST /api/v1/stop: whatever job runs; never fails
static void api_v1_stop(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    activity_t before = activity_get();
    if (before == ACTIVITY_NONE) {
        activity_start_pending(&before);    // a start asked and not yet begun is what the stop stops
    }
    // As POST /api/v1/update/stop: an install under way is not stopped, and is not said stopped
    update_status_t update;
    update_status(&update);
    if (before == ACTIVITY_UPDATE && update.state == UPDATE_INSTALLING) {
        api_error(reply, 409, "busy", NULL, "installing: the restart into its trial is under way", NULL);
        return;
    }
    bool stopped = activity_request_stop(ACTIVITY_NONE, ACTIVITY_BY_API);
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"stopped\":");
    http_json_bool(out, room, &len, stopped);
    http_json_raw(out, room, &len, ",\"activity\":");
    http_json_string(out, room, &len, activity_name(before));
    http_json_raw(out, room, &len, "}");
    api_send(reply, stopped ? 202 : 200, room, len);
}


// --- A numbered log read from where a client left off: the event log, and the throws (ADR-016, gate 1)

// A log: its list's name in the reply, its newest's name ("next" for the events, as v1 named it), its numbers, and
// one item written by its number (false when it is no longer kept)
typedef struct {
    const char *items;
    const char *newest_name;
    uint32_t (*first)(void);
    uint32_t (*newest)(void);
    bool (*write)(uint32_t number, char *out, size_t room, size_t *len);
} api_v1_log_t;

typedef struct {
    const api_v1_log_t *log;
    uint32_t after;     // asked after this number
    uint32_t cursor;    // the next to write
    uint32_t last;      // the newest when the reply began
    uint8_t phase;      // 0 the head, 1 the items, 2 the end
    bool wrote_one;     // an item is out: the next takes a comma
} api_v1_log_reply_t;

_Static_assert(sizeof(api_v1_log_reply_t) <= HTTP_SERVER_CONTEXT_MAX, "a log's reply lives in its slot");


static bool api_v1_log_more(void *ctx, char *buf, size_t room, size_t *len) {
    api_v1_log_reply_t *reading = ctx;
    const api_v1_log_t *log = reading->log;
    *len = 0;
    if (reading->phase == 0) {
        uint32_t first = log->first();
        http_json_raw(buf, room, len, "{\"boot\":");
        http_json_unsigned(buf, room, len, api_v1_boot_id());
        http_json_member(buf, room, len, "now_ms");
        http_json_u64(buf, room, len, chip_time_us() / 1000u);
        http_json_member(buf, room, len, "first");
        http_json_unsigned(buf, room, len, first);
        http_json_member(buf, room, len, log->newest_name);
        http_json_unsigned(buf, room, len, reading->last);
        http_json_member(buf, room, len, log->items);
        http_json_raw(buf, room, len, "[");
        reading->cursor = reading->after + 1 > first ? reading->after + 1 : first;
        reading->phase = 1;
        return true;
    }
    if (reading->phase == 1) {
        while (reading->cursor >= 1 && reading->cursor <= reading->last) {
            size_t mark = *len;
            if (reading->wrote_one) {
                http_json_raw(buf, room, len, ",");
            }
            if (!log->write(reading->cursor, buf, room, len)) {
                *len = mark;
                buf[mark] = '\0';
                reading->cursor += 1;   // gone while the reply was made: the client sees the gap
                continue;
            }
            if (!http_json_fits(room, *len)) {
                *len = mark;            // the next chunk begins with it
                buf[mark] = '\0';
                return true;
            }
            reading->wrote_one = true;
            reading->cursor += 1;
        }
        reading->phase = 2;
        return true;
    }
    http_json_raw(buf, room, len, "]}");
    return false;
}


static void api_v1_log_reply(const api_v1_log_t *log, http_server_reply_t *reply, uint32_t after) {
    api_v1_log_reply_t *reading = http_server_reply_context(reply, sizeof(api_v1_log_reply_t));
    memset(reading, 0, sizeof(*reading));
    reading->log = log;
    reading->after = after;
    reading->last = log->newest();
    http_server_reply_stream(reply, 200, "application/json", api_v1_log_more, reading);
}


// A held read's log and the number it was held after
typedef struct {
    const api_v1_log_t *log;
    uint32_t after;
} api_v1_log_held_t;


static bool api_v1_log_ready(void *ctx) {
    const api_v1_log_held_t *held = ctx;
    return held->log->newest() != held->after;
}


// A held read resumed: its after read again from its query (a parked request keeps its request)
static void api_v1_log_resume(const api_v1_log_t *log, const http_server_request_t *request,
                              http_server_reply_t *reply) {
    char value[16];
    uint32_t after = 0;
    if (http_server_query_value(request->query, "after", value, sizeof(value))) {
        after = (uint32_t) strtoul(value, NULL, 10);
    }
    api_v1_log_reply(log, reply, after);
}


// GET of a log ?after=N[&wait=s]: the items after N; with wait, held until there is one after N or the time is out
static void api_v1_log_get(const api_v1_log_t *log, http_server_handler_t resume, const http_server_request_t *request,
                           http_server_reply_t *reply) {
    char value[16];
    uint32_t after = 0;
    if (http_server_query_value(request->query, "after", value, sizeof(value))) {
        char *end;
        unsigned long parsed = strtoul(value, &end, 10);
        if (end == value || *end != '\0') {
            api_error(reply, 400, "wrong_type", "after", "after is a number of the list's", NULL);
            return;
        }
        after = (uint32_t) parsed;
    }
    if (http_server_query_value(request->query, "wait", value, sizeof(value))) {
        long wait_s = strtol(value, NULL, 10);
        if (wait_s < 1 || wait_s > API_V1_EVENTS_WAIT_S_MAX) {
            api_error(reply, 400, "out_of_range", "wait", "wait is 1 to 30 s", "\"min\":1,\"max\":30");
            return;
        }
        // Held only when the client is up to date. After a number above the newest it read before a restart: answered
        // at once, so it sees the new boot now, not when its hold ends (review Q2)
        if (log->newest() == after) {
            api_v1_log_held_t *held = http_server_reply_context(reply, sizeof(api_v1_log_held_t));
            held->log = log;
            held->after = after;
            http_server_reply_park(reply, api_v1_log_ready, held, (uint32_t) wait_s * 1000, resume);
            return;
        }
    }
    api_v1_log_reply(log, reply, after);
}


static bool api_v1_event_write(uint32_t number, char *out, size_t room, size_t *len) {
    event_t event;
    if (!events_get(number, &event)) {
        return false;
    }
    events_write_json(&event, out, room, len);
    return true;
}


static const api_v1_log_t api_v1_events_log = {.items = "events", .newest_name = "next", .first = events_first_seq,
                                               .newest = events_latest_seq, .write = api_v1_event_write};


static void api_v1_events_resume(const http_server_request_t *request, http_server_reply_t *reply) {
    api_v1_log_resume(&api_v1_events_log, request, reply);
}


// GET /api/v1/events?after=N[&wait=s]
static void api_v1_get_events(const http_server_request_t *request, http_server_reply_t *reply) {
    api_v1_log_get(&api_v1_events_log, api_v1_events_resume, request, reply);
}


static uint32_t api_v1_throws_first(void) {
    return charge_throws_first();
}


static uint32_t api_v1_throws_newest(void) {
    return charge_throws_newest();
}


static bool api_v1_throw_write(uint32_t number, char *out, size_t room, size_t *len) {
    charge_throw_t record;
    if (number > UINT16_MAX || !charge_throws_get((uint16_t) number, &record)) {
        return false;
    }
    charge_throws_write_json(&record, out, room, len);
    return true;
}


static const api_v1_log_t api_v1_throws_log = {.items = "throws", .newest_name = "newest",
                                               .first = api_v1_throws_first, .newest = api_v1_throws_newest,
                                               .write = api_v1_throw_write};


static void api_v1_throws_resume(const http_server_request_t *request, http_server_reply_t *reply) {
    api_v1_log_resume(&api_v1_throws_log, request, reply);
}


// GET /api/v1/charge/throws?after=N[&wait=s] (ADR-016, gate 1): each throw's record, read as the event log is
static void api_v1_get_throws(const http_server_request_t *request, http_server_reply_t *reply) {
    api_v1_log_get(&api_v1_throws_log, api_v1_throws_resume, request, reply);
}

// --- The event stream (ADR-008, gate 2): the event log as it happens, as server-sent events

// The state again after this long quiet, so each end knows the other is there: not a comment, which a browser's
// event source never shows its page (found in ADR-008's gate 3)
#define API_V1_STREAM_KEEP_ALIVE_MS 15000
#define API_V1_STREAM_STATE_MIN_MS 100      // the state no oftener: the weight comes at the scale's rate, or this
#define API_V1_STREAM_RETRY_MS 3000         // how soon a browser's event source opens it again once it drops

typedef struct {
    uint32_t next;          // the next event to send
    uint32_t sig;           // the state last sent, in short: a new one goes when it differs
    uint32_t wrote_ms;      // the last bytes made
    uint32_t state_ms;      // the last state sent
    uint8_t phase;          // 0 the unit, 1 the state, 2 as things happen
    bool resumed;           // going on from the client's last event, nothing missed
} api_v1_stream_t;

_Static_assert(sizeof(api_v1_stream_t) <= HTTP_SERVER_CONTEXT_MAX, "the stream's state lives in its slot");


static uint32_t stream_now_ms(void) {
    return (uint32_t) (chip_time_us() / 1000u);
}


static uint32_t stream_mix(uint32_t hash, uint32_t value) {
    return (hash ^ value) * 16777619u;     // FNV-1a's step, a word at a time
}


static uint32_t stream_float_bits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}


// What the state message says, in short: the job, the charge's state, throw, target, powder and weight, the purge's
// state and speed. Read every tick by each stream, so from the modes' status, never by making the message
static uint32_t stream_state_sig(void) {
    charge_status_t charge;
    charge_mode_get_status(&charge);
    cleanup_status_t purge;
    cleanup_mode_get_status(&purge);
    uint32_t hash = 2166136261u;
    hash = stream_mix(hash, (uint32_t) activity_get());
    hash = stream_mix(hash, (uint32_t) (uintptr_t) charge.state);
    hash = stream_mix(hash, (uint32_t) charge.throw_number);
    hash = stream_mix(hash, (uint32_t) charge.paused | (uint32_t) charge.in_throw << 1);
    hash = stream_mix(hash, stream_float_bits(charge.target));
    hash = stream_mix(hash, (uint32_t) profile_get_selected_idx());
    hash = stream_mix(hash, (uint32_t) charge_profiles_chosen());
    hash = stream_mix(hash, (uint32_t) charge.last_throw);
    hash = stream_mix(hash, stream_float_bits(scale_get_current_measurement()));
    hash = stream_mix(hash, (uint32_t) (uintptr_t) purge.state);
    hash = stream_mix(hash, stream_float_bits(purge.speed_rps));
    return hash;
}


static void stream_unit(api_v1_stream_t *stream, char *buf, size_t room, size_t *len) {
    http_json_raw(buf, room, len, "event: unit\ndata: {\"boot\":");
    http_json_unsigned(buf, room, len, api_v1_boot_id());
    http_json_raw(buf, room, len, ",\"first\":");
    http_json_integer(buf, room, len, (long) events_first_seq());
    http_json_raw(buf, room, len, ",\"newest\":");
    http_json_integer(buf, room, len, (long) events_latest_seq());
    http_json_raw(buf, room, len, ",\"resumed\":");
    http_json_bool(buf, room, len, stream->resumed);
    http_json_raw(buf, room, len, "}\n\n");
}


static void stream_state(api_v1_stream_t *stream, char *buf, size_t room, size_t *len) {
    stream->sig = stream_state_sig();
    stream->state_ms = stream_now_ms();
    http_json_raw(buf, room, len, "event: state\ndata: {\"activity\":");
    http_json_string(buf, room, len, activity_name(activity_get()));
    http_json_raw(buf, room, len, ",\"charge\":");
    write_charge(buf, room, len);
    http_json_raw(buf, room, len, ",\"purge\":");
    write_purge(buf, room, len);
    http_json_raw(buf, room, len, "}\n\n");
}


static bool api_v1_stream_more(void *ctx, char *buf, size_t room, size_t *len) {
    api_v1_stream_t *stream = ctx;
    *len = 0;
    if (stream->phase == 0) {
        char retry[24];
        snprintf(retry, sizeof(retry), "retry: %u\n", (unsigned) API_V1_STREAM_RETRY_MS);
        http_json_raw(buf, room, len, retry);
        stream_unit(stream, buf, room, len);
        stream->phase = 1;
    }
    else if (stream->phase == 1) {
        stream_state(stream, buf, room, len);
        stream->phase = 2;
    }
    else {
        // Events missed (more than the log keeps came while it was not read): said, then on from the oldest kept
        uint32_t first = events_first_seq();
        if (stream->next < first) {
            stream->resumed = false;
            stream->next = first;
            stream_unit(stream, buf, room, len);
        }
        uint32_t latest = events_latest_seq();
        while (stream->next <= latest) {
            event_t event;
            if (!events_get(stream->next, &event)) {
                stream->next += 1;
                continue;
            }
            size_t mark = *len;
            char id[32];
            snprintf(id, sizeof(id), "id: %lu-%lu\ndata: ", (unsigned long) api_v1_boot_id(),
                     (unsigned long) stream->next);
            http_json_raw(buf, room, len, id);
            events_write_json(&event, buf, room, len);
            http_json_raw(buf, room, len, "\n\n");
            if (!http_json_fits(room, *len)) {
                *len = mark;    // the next chunk begins with it
                buf[mark] = '\0';
                break;
            }
            stream->next += 1;
        }
        uint32_t now = stream_now_ms();
        if (*len == 0 && stream_state_sig() != stream->sig && now - stream->state_ms >= API_V1_STREAM_STATE_MIN_MS) {
            stream_state(stream, buf, room, len);
        }
        if (*len == 0 && now - stream->wrote_ms >= API_V1_STREAM_KEEP_ALIVE_MS) {
            stream_state(stream, buf, room, len);
        }
    }
    if (*len > 0) {
        stream->wrote_ms = stream_now_ms();
    }
    return true;    // it never ends: the client closes it, or the unit restarts
}


static bool api_v1_stream_ready(void *ctx) {
    api_v1_stream_t *stream = ctx;
    uint32_t now = stream_now_ms();
    return events_latest_seq() >= stream->next ||
           now - stream->wrote_ms >= API_V1_STREAM_KEEP_ALIVE_MS ||
           (now - stream->state_ms >= API_V1_STREAM_STATE_MIN_MS && stream_state_sig() != stream->sig);
}


// Where a stream goes on from: a browser's Last-Event-ID ("<boot>-<seq>"), or ?after=N from a client that read the
// log before. Of this boot and still kept, the next after it; otherwise the newest, and the client reads afresh
static bool stream_resume_after(const http_server_request_t *request, uint32_t *after) {
    char value[24];
    unsigned long seq;
    if (request->last_event_id != NULL) {
        char *dash;
        unsigned long boot = strtoul(request->last_event_id, &dash, 10);
        if (*dash != '-' || boot != api_v1_boot_id()) {
            return false;
        }
        seq = strtoul(dash + 1, NULL, 10);
    }
    else if (http_server_query_value(request->query, "after", value, sizeof(value))) {
        seq = strtoul(value, NULL, 10);
    }
    else {
        return false;
    }
    if (seq > events_latest_seq() || seq + 1 < events_first_seq()) {
        return false;
    }
    *after = (uint32_t) seq;
    return true;
}


// GET /api/v1/events/stream
static void api_v1_get_events_stream(const http_server_request_t *request, http_server_reply_t *reply) {
    api_v1_stream_t *stream = http_server_reply_context(reply, sizeof(api_v1_stream_t));
    memset(stream, 0, sizeof(*stream));
    uint32_t after = 0;
    stream->resumed = stream_resume_after(request, &after);
    stream->next = stream->resumed ? after + 1 : events_latest_seq() + 1;
    stream->wrote_ms = stream_now_ms();
    http_server_reply_live(reply, "text/event-stream", api_v1_stream_more, api_v1_stream_ready, stream);
}


// --- The scale

// The longest a read of the weight waits for a reading asked since (ADR-019): an asked scale's first ask, and its answer
#define API_V1_SCALE_READ_MS 1000u

static void reply_scale(http_server_reply_t *reply, int status) {
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"weight\":");
    // A read of the weight: an asked scale (the G&G) is asked again, and its reading waited for (ADR-019, gate 1)
    http_json_number(out, room, &len, scale_read_weight(API_V1_SCALE_READ_MS), 6);
    http_json_raw(out, room, &len, ",\"driver\":");
    if (scale_reads()) {
        http_json_string(out, room, &len, scale_driver_api_name(scale_get_running_driver()));
    }
    else {
        http_json_raw(out, room, &len, "null");     // none runs: the stored make is not in this build
    }
    http_json_raw(out, room, &len, ",\"simulated\":");
    http_json_bool(out, room, &len, scale_simulation_is_on());
    http_json_raw(out, room, &len, ",\"usual_interval_ms\":");
    http_json_integer(out, room, &len, (long) scale_get_usual_interval_ms());
    http_json_raw(out, room, &len, ",\"bad_frames\":");
    http_json_integer(out, room, &len, (long) scale_get_bad_frames());
    http_json_raw(out, room, &len, scale_can_zero() ? ",\"actions\":[\"zero\"]}" : ",\"actions\":[]}");
    api_send(reply, status, room, len);
}


static void api_v1_get_scale(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    reply_scale(reply, 200);
}


/*
 * POST /api/v1/scale/zero (api_v1.md, "A zero over the API"): taken with no job, in a cleanup and in `fault`; while
 * the unit waits for zero only to put right a drift; refused once a throw pours. Checked and sent under the lock the
 * charge takes to pour, so no zero lands as a throw begins to pour.
 */
static void api_v1_scale_zero(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    if (!scale_can_zero()) {
        api_error(reply, 501, "not_supported", NULL, "this make of scale cannot be asked to zero", NULL);
        return;
    }
    activity_lock();
    activity_t activity = activity_get();
    charge_status_t charge;
    charge_mode_get_status(&charge);
    float weight = scale_get_current_measurement();
    float band = API_V1_ZERO_BAND_MARGINS * charge_mode_get_stored()->set_point_mean_margin;
    const char *refused = NULL;
    bool off_zero = false;
    // A charge asked and not yet begun (`starting`) is before its pour, as `zeroing` is: its first throw pours from
    // this zero, so only a drift is zeroed. Before, a zero then was taken whatever the pan held (review D3)
    bool before_pour = strcmp(charge.state, "starting") == 0 || strcmp(charge.state, "zeroing") == 0;
    if (before_pour) {
        off_zero = !(fabsf(weight) <= band);
    }
    else if (activity == ACTIVITY_CHARGE && strcmp(charge.state, "fault") != 0) {
        refused = "a throw pours, or the unit waits for the cup: a zero now would start a throw on whatever is on "
                  "the pan";
    }
    if (refused == NULL && !off_zero) {
        scale_ask_zero();
    }
    activity_unlock();

    if (refused != NULL) {
        api_busy(reply, refused);
        return;
    }
    if (off_zero) {
        char extra[48];
        char message[160];
        size_t used = 0;
        char weight_text[24];
        weight_text[0] = '\0';
        http_json_number(weight_text, sizeof(weight_text), &used, weight, 6);
        snprintf(extra, sizeof(extra), "\"weight\":%s", weight_text);
        snprintf(message, sizeof(message), "the scale reads %s; over the API a zero puts right only a drift; empty "
                 "the cup or put it on, or zero at the unit", weight_text);
        api_error(reply, 409, "weight_off_zero", NULL, message, extra);
        return;
    }
    reply_scale(reply, 200);
}


// --- The gate, when one is handed over (gate.h): its routes, and its entries in the index and the schema, are the
// API's only then (ADR-006, gate 9)

static void reply_gate(http_server_reply_t *reply, int status) {
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    const char *state;
    bool has_ratio = true;
    float ratio = gate_ratio();
    if (!gate_enabled()) {
        state = "disabled";
        has_ratio = false;
    }
    else if (gate_state() == GATE_DISABLED) {
        state = "held";     // the menu's "Disable": the servo moved no more, at its last duty
    }
    else if (ratio <= 0.0001f) {
        state = "open";
    }
    else if (ratio >= 0.9999f) {
        state = "closed";
    }
    else {
        state = "partial";
    }
    http_json_raw(out, room, &len, "{\"state\":");
    http_json_string(out, room, &len, state);
    http_json_raw(out, room, &len, ",\"ratio\":");
    if (has_ratio) {
        http_json_float(out, room, &len, ratio);
    }
    else {
        http_json_raw(out, room, &len, "null");
    }
    http_json_raw(out, room, &len, "}");
    api_send(reply, status, room, len);
}


static void api_v1_get_gate(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    reply_gate(reply, 200);
}


// PATCH /api/v1/gate: {"ratio": 0.5}, 0 open to 1 closed; the move is the gate's own task's, not waited for
static void api_v1_patch_gate(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"ratio"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 1)) {
        return;
    }
    const http_json_member_t *ratio_member = api_member(members, count, "ratio");
    double ratio;
    if (ratio_member == NULL || !http_json_number_value(ratio_member, &ratio)) {
        api_error(reply, 400, "wrong_type", "ratio", "ratio is a number, and is given", NULL);
        return;
    }
    if (ratio < 0.0 || ratio > 1.0) {
        api_error(reply, 400, "out_of_range", "ratio", "ratio is 0, open, to 1, closed", "\"min\":0,\"max\":1");
        return;
    }
    if (!gate_enabled()) {
        api_error(reply, 409, "gate_disabled", NULL, "the gate is off in its settings", NULL);
        return;
    }
    activity_lock();
    bool in_throw = activity_in_throw();
    bool walking = activity_get() == ACTIVITY_GATE_WALK;
    if (!in_throw && !walking) {
        gate_set_ratio((gate_ratio_t) ratio, false);
    }
    activity_unlock();
    if (in_throw || walking) {
        api_busy(reply, walking ? "the gate is being set up" : "the gate is the throw's while one is under way");
        return;
    }
    reply_gate(reply, 200);
}


// --- The motors

static void write_motor(char *out, size_t room, size_t *len, motor_select_t motor) {
    http_json_raw(out, room, len, "{\"speed_rps\":");
    http_json_float(out, room, len, motor_get_velocity(motor));
    http_json_raw(out, room, len, ",\"driver\":");
    const char *driver = motor_driver_get_status_string(motor);
    http_json_string(out, room, len, driver != NULL ? driver : "absent");
    http_json_raw(out, room, len, "}");
}


static void api_v1_get_motors(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"coarse\":");
    write_motor(out, room, &len, SELECT_COARSE_TRICKLER_MOTOR);
    http_json_raw(out, room, &len, ",\"fine\":");
    write_motor(out, room, &len, SELECT_FINE_TRICKLER_MOTOR);
    http_json_raw(out, room, &len, "}");
    api_send(reply, 200, room, len);
}


// --- The update (ADR-004; api_v1.md, "Firmware updates")

static const char *update_state_name(update_state_t state) {
    switch (state) {
        case UPDATE_STARTING: return "starting";
        case UPDATE_RECEIVING: return "receiving";
        case UPDATE_CHECKING: return "checking";
        case UPDATE_READY: return "ready";
        case UPDATE_INSTALLING: return "installing";
        case UPDATE_ENDING: return "ending";
        case UPDATE_IDLE:
        default: return "idle";
    }
}


static const char *update_result_name(update_result_t result) {
    switch (result) {
        case UPDATE_RESULT_CONFIRMED: return "confirmed";
        case UPDATE_RESULT_BACK: return "back";
        case UPDATE_RESULT_REFUSED: return "refused";
        case UPDATE_RESULT_STOPPED: return "stopped";
        case UPDATE_RESULT_TIME: return "time";
        case UPDATE_RESULT_NONE:
        default: return "none";
    }
}


static void write_text_or_null(char *out, size_t room, size_t *len, const char *text) {
    if (text != NULL) {
        http_json_string(out, room, len, text);
    }
    else {
        http_json_raw(out, room, len, "null");
    }
}


static void reply_update(http_server_reply_t *reply, int status) {
    update_status_t update;
    update_status(&update);
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    char slot[2] = {update.slot, '\0'};
    http_json_raw(out, room, &len, "{\"state\":");
    http_json_string(out, room, &len, update_state_name(update.state));
    http_json_raw(out, room, &len, ",\"running\":{\"version\":");
    http_json_string(out, room, &len, update.version);
    http_json_raw(out, room, &len, ",\"block\":");
    http_json_string(out, room, &len, update.block);
    http_json_raw(out, room, &len, ",\"slot\":");
    http_json_string(out, room, &len, slot);
    http_json_raw(out, room, &len, ",\"trial\":");
    http_json_bool(out, room, &len, update.on_trial);
    http_json_raw(out, room, &len, "},\"takes\":");
    http_json_string(out, room, &len, update.takes);
    http_json_raw(out, room, &len, ",\"free_bytes\":");
    http_json_integer(out, room, &len, (long) update.free_bytes);
    http_json_raw(out, room, &len, ",\"received\":");
    http_json_integer(out, room, &len, (long) update.received);
    http_json_raw(out, room, &len, ",\"expected\":");
    http_json_integer(out, room, &len, (long) update.expected);
    http_json_raw(out, room, &len, ",\"download\":");
    http_json_bool(out, room, &len, update.download);
    // The poll (ADR-010, gate 5): its state, and the release it found
    update_poll_status_t poll;
    update_poll_status(&poll);
    static const char *const poll_states[] = {"idle", "checking", "up_to_date", "found", "failed"};
    http_json_raw(out, room, &len, ",\"poll\":{\"state\":");
    http_json_string(out, room, &len, poll_states[poll.state]);
    http_json_raw(out, room, &len, ",\"error\":");
    write_text_or_null(out, room, &len, poll.state == UPDATE_POLL_FAILED ? poll.error : NULL);
    http_json_raw(out, room, &len, "},\"found\":");
    if (poll.state != UPDATE_POLL_FOUND) {
        http_json_raw(out, room, &len, "null");
    }
    else {
        char block[16];
        update_version_text(poll.block, block, sizeof(block));
        http_json_raw(out, room, &len, "{\"version\":");
        http_json_string(out, room, &len, poll.version);
        http_json_raw(out, room, &len, ",\"block\":");
        http_json_string(out, room, &len, block);
        http_json_raw(out, room, &len, ",\"note\":");
        http_json_string(out, room, &len, poll.note);
        http_json_raw(out, room, &len, ",\"importance\":");
        http_json_string(out, room, &len, poll.critical ? "critical" : "normal");
        http_json_raw(out, room, &len, ",\"channel\":");
        http_json_string(out, room, &len, poll.channel == UPDATE_CHANNEL_BETA ? "beta" : "stable");
        // Where it was found: the bench host's address, or null from the stored source (ADR-010, gate 6, step 9)
        http_json_raw(out, room, &len, ",\"bench\":");
        write_text_or_null(out, room, &len, poll.bench[0] != '\0' ? poll.bench : NULL);
        http_json_raw(out, room, &len, "}");
    }
    http_json_raw(out, room, &len, ",\"last\":");
    if (update.last.result == UPDATE_RESULT_NONE) {
        http_json_raw(out, room, &len, "null");
    }
    else {
        http_json_raw(out, room, &len, "{\"result\":");
        http_json_string(out, room, &len, update_result_name(update.last.result));
        char version[16];
        if (update.last.version != 0) {
            update_version_text(update.last.version, version, sizeof(version));
        }
        http_json_raw(out, room, &len, ",\"version\":");
        write_text_or_null(out, room, &len, update.last.version != 0 ? version : NULL);
        http_json_raw(out, room, &len, ",\"code\":");
        write_text_or_null(out, room, &len, update.last.code);
        http_json_raw(out, room, &len, ",\"message\":");
        write_text_or_null(out, room, &len, update.last.message);
        // Why a trial went back, and the settings a kept one reset (ADR-008, gate 2); kept across restarts
        http_json_raw(out, room, &len, ",\"reason\":");
        write_text_or_null(out, room, &len, update.last.result == UPDATE_RESULT_BACK ?
                                            events_reason_name((event_reason_t) update.last.reason) : NULL);
        http_json_raw(out, room, &len, ",\"reset\":");
        if (update.last.result == UPDATE_RESULT_CONFIRMED) {
            update_write_reset(update.last.reset, out, room, &len);
        }
        else {
            http_json_raw(out, room, &len, "null");
        }
        http_json_raw(out, room, &len, "}");
    }
    if (update.state == UPDATE_INSTALLING) {
        // How long the restart's silence may last before the page says the unit is not back
        http_json_raw(out, room, &len, ",\"back_within_s\":");
        http_json_integer(out, room, &len, (long) update_back_within_s());
    }
    http_json_raw(out, room, &len, "}");
    api_send(reply, status, room, len);
}


static void api_v1_get_update(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    reply_update(reply, 200);
}


static void api_v1_update_start(const http_server_request_t *request, http_server_reply_t *reply) {
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    static const char *const allowed[] = {"download"};
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 1)) {
        return;
    }
    // "download": true, the job fetches the release the poll found itself, and installs it once checked (ADR-010)
    const http_json_member_t *download = api_member(members, count, "download");
    if (download != NULL && download->kind != HTTP_JSON_BOOLEAN) {
        api_error(reply, 400, "wrong_type", "download", "true or false", NULL);
        return;
    }
    bool fetch = download != NULL && download->value[0] == 't';
    switch (fetch ? update_request_download(ACTIVITY_BY_API) : update_request_start(ACTIVITY_BY_API)) {
        case UPDATE_START_OK:
            reply_update(reply, 202);
            break;
        case UPDATE_START_NOTHING_FOUND:
            api_error(reply, 409, "not_found", NULL, "no update is found: POST /api/v1/update/check first", NULL);
            break;
        case UPDATE_START_NO_SLOTS:
            api_error(reply, 500, "failed", NULL, "the image slots are not known: no update can be written", NULL);
            break;
        case UPDATE_START_ON_TRIAL:
            api_error(reply, 409, "busy", NULL,
                      "the image running is on trial: an update waits until it is confirmed on its network", NULL);
            break;
        case UPDATE_START_BUSY:
        default:
            api_busy(reply, "a job runs, a start is asked, a poll runs, or a person has a view open at the unit");
            break;
    }
}


// POST /api/v1/update/check: a poll of the update's source now (ADR-010, gate 5)
static void api_v1_update_check(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    switch (update_poll_ask()) {
        case UPDATE_POLL_ASKED:
            reply_update(reply, 202);
            break;
        case UPDATE_POLL_NO_NETWORK:
            api_error(reply, 409, "no_network", NULL,
                      "not joined to a network as a station: the unit's own access point has no internet", NULL);
            break;
        case UPDATE_POLL_BUSY:
        default:
            api_busy(reply, "a poll runs, or the update does");
            break;
    }
}


static void api_v1_update_install(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    if (!update_install(ACTIVITY_BY_API)) {
        api_error(reply, 409, "not_ready", NULL, "no image is ready: PUT /api/v1/update/image first", NULL);
        return;
    }
    reply_update(reply, 202);
}


static void api_v1_update_stop(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    update_status_t update;
    update_status(&update);
    if (update.state == UPDATE_INSTALLING) {
        api_error(reply, 409, "busy", NULL, "installing: the restart into its trial is under way", NULL);
        return;
    }
    reply_update(reply, activity_request_stop(ACTIVITY_UPDATE, ACTIVITY_BY_API) ? 202 : 200);
}


// PUT /api/v1/update/image: the image in pieces, written into the free slot as it comes (update.c)
static bool api_v1_update_image_begin(const http_server_request_t *request, http_server_reply_t *reply) {
    if (request->body_is_json) {
        http_server_reply_error(reply, 415, "wrong_media_type", "the image is sent as application/octet-stream");
        return false;
    }
    uint32_t *token = http_server_reply_context(reply, sizeof(uint32_t));
    if (token == NULL) {
        api_error(reply, 500, "failed", NULL, "no room for the upload's state", NULL);
        return false;
    }
    int status;
    update_refusal_t refused = update_image_begin((uint32_t) request->body_len, &status, token);
    if (refused.code != NULL) {
        api_error(reply, status, refused.code, NULL, refused.message, NULL);
        return false;
    }
    return true;
}


static bool api_v1_update_image_piece(void *ctx, const char *data, size_t len) {
    return update_image_piece(*(const uint32_t *) ctx, (const uint8_t *) data, len);
}


static void api_v1_update_image_end(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    const uint32_t *token = http_server_reply_context(reply, sizeof(uint32_t));
    int status;
    update_refusal_t refused = update_image_end(token != NULL ? *token : 0, &status);
    if (refused.code != NULL) {
        api_error(reply, status, refused.code, NULL, refused.message, NULL);
        return;
    }
    reply_update(reply, 200);
}


static void api_v1_update_image_abort(void *ctx) {
    update_image_abort(*(const uint32_t *) ctx);
}


static const http_server_upload_t api_v1_update_image = {
    .begin = api_v1_update_image_begin,
    .piece = api_v1_update_image_piece,
    .end = api_v1_update_image_end,
    .abort = api_v1_update_image_abort,
};


// --- The system

static void api_v1_get_system(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    char unit_id[UNIT_ID_LENGTH + 1];
    unit_id_get(unit_id, sizeof(unit_id));
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"firmware\":{\"version\":");
    http_json_string(out, room, &len, version_string);
    http_json_raw(out, room, &len, ",\"vcs\":");
    http_json_string(out, room, &len, vcs_hash);
    http_json_raw(out, room, &len, ",\"build\":");
    http_json_string(out, room, &len, build_type);
    http_json_raw(out, room, &len, "},\"board\":");
    http_json_string(out, room, &len, system_board_name());
    http_json_raw(out, room, &len, ",\"unit_id\":");
    http_json_string(out, room, &len, unit_id);
    http_json_raw(out, room, &len, ",\"uptime_s\":");
    http_json_integer(out, room, &len, (long) (chip_time_us() / 1000000u));
    http_json_raw(out, room, &len, ",\"activity\":");
    http_json_string(out, room, &len, activity_name(activity_get()));
    http_json_raw(out, room, &len, ",\"restart_pending\":");
    http_json_bool(out, room, &len, settings_restart_pending());
    http_json_raw(out, room, &len, ",\"set_up\":");
    http_json_bool(out, room, &len, wireless_set_up());
    http_json_raw(out, room, &len, "}");
    api_send(reply, 200, room, len);
}


// A restart, or an erase and a restart, once the reply is out: a task of its own, so the server goes on
static void api_v1_restart_task(void *erase) {
    vTaskDelay(pdMS_TO_TICKS(API_V1_RESTART_DELAY_MS));
    http_server_close_all(1000);    // each client told the unit has gone, not left with a request that hangs
    eeprom_erase_t erased = erase != NULL ? eeprom_erase() : EEPROM_ERASED;
    if (erased != EEPROM_ERASED) {
        // Failed, its lock held to the restart; or refused since the request was taken: the screen says so first
        // (ADR-017, gate 1)
        const api_v1_screen_t *screen = api_v1_screen();
        if (screen != NULL && screen->say != NULL) {
            bool failed = erased == EEPROM_ERASE_FAILED;
            screen->say("Factory reset", failed ? "failed: settings" : "not done: the unit",
                        failed ? "may be left in part" : "restarts as it was");
            vTaskDelay(pdMS_TO_TICKS(API_V1_ERASE_FAILED_SHOWN_MS));
        }
    }
    chip_restart(0);
    vTaskDelete(NULL);
}


static bool api_v1_restart_later(bool erase) {
    return rtos_task_start(api_v1_restart_task, "Restart", 2048, erase ? (void *) 1 : NULL, 2, NULL);
}


// POST /api/v1/agent/hello {"name": "..."}: an agent says it is here, and the screen shows who for about 2 s, flashing
// first after a quiet spell (the screen's hello, api_v1.h). The owner's mode for fun (2026-11-17), listed in the index and the
// schema since ADR-008's gate 2 as the kind agent. It changes nothing but the screen, and never over a charge
static void api_v1_agent_hello(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"name"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 1)) {
        return;
    }
    char name[API_V1_HELLO_NAME_MAX + 1] = "Claude-chan";
    const http_json_member_t *member = api_member(members, count, "name");
    if (!api_text(reply, member, "name")) {
        return;
    }
    if (member != NULL) {
        bool fits = http_json_string_value(member, name, sizeof(name)) && name[0] != '\0';
        for (const char *at = name; fits && *at != '\0'; at += 1) {
            fits = *at >= 0x20 && *at <= 0x7e;      // the screen's fonts have printable ASCII only
        }
        if (!fits) {
            api_error(reply, 400, "bad_value", "name", "printable ASCII, 1 to 16 characters", NULL);
            return;
        }
    }
    bool flash = false;
    const api_v1_screen_t *screen = api_v1_screen();
    if (screen == NULL || !screen->hello(name, &flash)) {
        api_busy(reply, screen == NULL ? "this build has no screen" : "a charge has the screen");
        return;
    }
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"shown\":true,\"name\":");
    http_json_string(out, room, &len, name);
    http_json_raw(out, room, &len, ",\"flash\":");
    http_json_bool(out, room, &len, flash);
    http_json_raw(out, room, &len, "}");
    api_send(reply, 200, room, len);
}


// --- The web's PIN (ADR-016, gate 3): a lock against mistakes and meddling, not security

#define API_V1_PIN_WRONG_MOST 5             // wrong in a row, and every write is refused for a while
#define API_V1_PIN_LOCKED_MS 60000

static uint8_t api_v1_pin_wrong = 0;
static bool api_v1_pin_locked = false;
static uint32_t api_v1_pin_locked_at_ms = 0;


// The server's guard: with the switch on, every write needs the PIN on the unit's Wi-Fi page, by the Cookie pin=,
// but a client's that reached the unit by its own hotspot; five wrong in a row lock every write for a minute. A write
// with no PIN is refused, and not counted as wrong
static int api_v1_pin_guard(const char *pin, const uint8_t peer[4], const uint8_t reached[4], const char **code,
                            const char **message, uint32_t *retry_after_s) {
    if (!wireless_pin_required() || wireless_reached_by_hotspot(peer, reached)) {
        return 0;
    }
    uint32_t now_ms = (uint32_t) (chip_time_us() / 1000u);
    if (api_v1_pin_locked) {
        uint32_t past_ms = now_ms - api_v1_pin_locked_at_ms;
        if (past_ms < API_V1_PIN_LOCKED_MS) {
            *code = "pin_locked";
            *message = "five wrong PINs in a row: every write is refused for a minute";
            *retry_after_s = (API_V1_PIN_LOCKED_MS - past_ms + 999u) / 1000u;
            return 429;
        }
        api_v1_pin_locked = false;
    }
    if (pin[0] == '\0') {
        *code = "pin_required";
        *message = "this unit asks for the PIN on its Wi-Fi page: send it with the write, as the Cookie pin=<digits>";
        return 401;
    }
    if (!wireless_pin_matches(pin)) {
        api_v1_pin_wrong += 1;
        if (api_v1_pin_wrong >= API_V1_PIN_WRONG_MOST) {
            api_v1_pin_wrong = 0;
            api_v1_pin_locked = true;
            api_v1_pin_locked_at_ms = now_ms;
            printf("API: five wrong PINs in a row; every write refused for a minute\n");
        }
        *code = "pin_wrong";
        *message = "not the PIN on the unit's Wi-Fi page: it is new at each start";
        return 401;
    }
    api_v1_pin_wrong = 0;
    return 0;
}


// A job runs, or a start is asked and about to begin: a restart or an erase would cut it
static bool api_job_runs_or_starts(void) {
    activity_t asked;
    return activity_job_runs() || activity_start_pending(&asked);
}


static void api_v1_system_restart(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    if (api_job_runs_or_starts()) {
        api_busy(reply, "a job runs or is starting: stop it first");
        return;
    }
    if (!api_v1_restart_later(false)) {
        http_server_reply_error(reply, 500, "failed", "the restart could not be set going");
        return;
    }
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"restarting\":true}");
    api_send(reply, 202, room, len);
}


static void api_v1_system_factory_reset(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"confirm"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 1)) {
        return;
    }
    const http_json_member_t *confirm = api_member(members, count, "confirm");
    char text[16];
    if (confirm == NULL || confirm->kind != HTTP_JSON_STRING || !http_json_string_value(confirm, text, sizeof(text)) ||
        strcmp(text, "factory_reset") != 0) {
        api_error(reply, 400, "confirm_missing", "confirm", "send {\"confirm\": \"factory_reset\"}: it cannot be undone", NULL);
        return;
    }
    if (api_job_runs_or_starts()) {
        api_busy(reply, "a job runs or is starting: stop it first");
        return;
    }
    if (config_holding_writes()) {
        api_error(reply, 409, "on_trial", NULL, "an update runs on trial: the image it may go back to would find no "
                  "settings. Try again once it is kept", NULL);
        return;
    }
    if (!eeprom_reachable()) {
        api_no_storage(reply);
        return;
    }
    if (!api_v1_restart_later(true)) {
        http_server_reply_error(reply, 500, "failed", "the factory reset could not be set going");
        return;
    }
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"resetting\":true}");
    api_send(reply, 202, room, len);
}


// --- The network

/*
 * The station's last join (ADR-008, gate 4): "station": {"state", "ssid", "address", "reason"}, whichever asked it
 * (the start's, the minute's retry, the set-up's)
 */
static void api_write_station(char *out, size_t room, size_t *len) {
    wireless_station_info_t station;
    wireless_get_station(&station);
    http_json_raw(out, room, len, ",\"station\":{\"state\":");
    http_json_string(out, room, len, station.state);
    http_json_raw(out, room, len, ",\"ssid\":");
    if (station.ssid[0] != '\0') {
        http_json_string(out, room, len, station.ssid);
    }
    else {
        http_json_raw(out, room, len, "null");
    }
    http_json_raw(out, room, len, ",\"address\":");
    if (station.address[0] != '\0') {
        http_json_string(out, room, len, station.address);
    }
    else {
        http_json_raw(out, room, len, "null");
    }
    http_json_raw(out, room, len, ",\"reason\":");
    if (station.reason != NULL) {
        http_json_string(out, room, len, station.reason);
    }
    else {
        http_json_raw(out, room, len, "null");
    }
    http_json_raw(out, room, len, ",\"joining_ms\":");
    http_json_integer(out, room, len, (long) station.joining_ms);
    http_json_raw(out, room, len, "}");
}


static void api_v1_write_network(http_server_reply_t *reply, int status);


static void api_v1_get_network(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    api_v1_write_network(reply, 200);
}


static void api_v1_write_network(http_server_reply_t *reply, int status) {
    wireless_info_t info;
    wireless_get_info(&info);
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"mode\":");
    http_json_string(out, room, &len, info.mode);
    http_json_raw(out, room, &len, ",\"ssid\":");
    http_json_string(out, room, &len, info.ssid);
    http_json_raw(out, room, &len, ",\"address\":");
    if (info.address[0]) {
        http_json_string(out, room, &len, info.address);
    }
    else {
        http_json_raw(out, room, &len, "null");
    }
    http_json_raw(out, room, &len, ",\"hostname\":");
    http_json_string(out, room, &len, info.hostname);
    http_json_raw(out, room, &len, ",\"rssi\":");
    if (info.has_rssi) {
        http_json_integer(out, room, &len, info.rssi);
    }
    else {
        http_json_raw(out, room, &len, "null");
    }
    api_write_station(out, room, &len);
    http_json_raw(out, room, &len, "}");
    api_send(reply, status, room, len);
}


// --- The set-up's networks and join (ADR-008, gate 4)

// {"scanning": ..., "networks": [{"ssid", "rssi", "auth"}, ...]}, strongest first: as many as the reply holds, so in a
// crowded place the weakest are left out, never the reply
static void api_v1_write_networks(http_server_reply_t *reply, int status) {
    static const char end[] = "]}";
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"scanning\":");
    http_json_bool(out, room, &len, wireless_scanning());
    http_json_raw(out, room, &len, ",\"networks\":[");
    wireless_network_t network;
    for (size_t idx = 0; wireless_network_at(idx, &network); idx += 1) {
        size_t before = len;
        http_json_raw(out, room, &len, idx == 0 ? "{\"ssid\":" : ",{\"ssid\":");
        http_json_string(out, room, &len, network.ssid);
        http_json_raw(out, room, &len, ",\"rssi\":");
        http_json_integer(out, room, &len, network.rssi);
        http_json_raw(out, room, &len, ",\"auth\":");
        http_json_string(out, room, &len, network.auth);
        http_json_raw(out, room, &len, "}");
        if (!http_json_fits(room, len + sizeof(end) - 1)) {
            len = before;
            out[len] = '\0';
            break;
        }
    }
    http_json_raw(out, room, &len, end);
    api_send(reply, status, room, len);
}


static void api_v1_get_networks(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    api_v1_write_networks(reply, 200);
}


// POST /api/v1/wifi/scan {}: two scans, merged; 202 with what is heard so far, `scanning` until they end
static void api_v1_wifi_scan(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    if (!wireless_scan_start()) {
        api_busy(reply, "a scan or a join runs");
        return;
    }
    api_v1_write_networks(reply, 202);
}


/*
 * POST /api/v1/wifi/join {"ssid", "password", "auth"}: the set-up's join, the hotspot kept up; 202 with the network, its
 * station joining. Joined, the network is stored and in effect; refused, nothing is stored. Only while the unit is
 * its own hotspot: on its network, a join would leave it
 */
static void api_v1_wifi_join(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"ssid", "password", "auth"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 3)) {
        return;
    }
    char ssid[40] = "";
    char key[72] = "";
    char auth[16] = "wpa2_mixed";
    const http_json_member_t *member = api_member(members, count, "ssid");
    if (!api_text(reply, member, "ssid") || !api_text(reply, api_member(members, count, "password"), "password") ||
        !api_text(reply, api_member(members, count, "auth"), "auth")) {
        return;
    }
    if (member == NULL || !http_json_string_value(member, ssid, sizeof(ssid))) {
        api_error(reply, 400, "wrong_type", "ssid", "ssid: the network's name, a string", NULL);
        return;
    }
    member = api_member(members, count, "password");
    if (member != NULL && !http_json_string_value(member, key, sizeof(key))) {
        api_error(reply, 400, "wrong_type", "password", "password: a string", NULL);
        return;
    }
    member = api_member(members, count, "auth");
    if (member != NULL && !http_json_string_value(member, auth, sizeof(auth))) {
        api_error(reply, 400, "not_a_choice", "auth", "auth: open, wpa_tkip, wpa2_aes or wpa2_mixed", NULL);
        return;
    }
    wireless_join_result_t taken = wireless_join(ssid, key, auth, ACTIVITY_BY_API);
    memset(key, 0, sizeof(key));
    switch (taken) {
        case WIRELESS_JOIN_TAKEN:
            break;
        case WIRELESS_JOIN_BUSY:
            api_busy(reply, "a scan or a join runs");
            return;
        case WIRELESS_JOIN_NOT_HOTSPOT:
            api_error(reply, 409, "not_on_hotspot", NULL,
                      "the unit is on its network: a join is the set-up's, while it is its own hotspot", NULL);
            return;
        case WIRELESS_JOIN_BAD_SSID:
            api_error(reply, 400, "out_of_range", "ssid", "ssid: 1 to 31 bytes", NULL);
            return;
        case WIRELESS_JOIN_BAD_KEY:
            api_error(reply, 400, "out_of_range", "password", "password: 8 to 63 bytes for a network with security",
                      NULL);
            return;
        case WIRELESS_JOIN_BAD_AUTH:
            api_error(reply, 400, "not_a_choice", "auth", "auth: open, wpa_tkip, wpa2_aes or wpa2_mixed", NULL);
            return;
    }
    api_v1_write_network(reply, 202);
}


// {"set_up", "step", "network", "phone", "hotspot"}: the set-up's stage (ADR-008, gate 4)
static void api_v1_write_setup(http_server_reply_t *reply) {
    wireless_info_t info;
    wireless_get_link(&info);
    char network[SETUP_NETWORK_MAX];
    setup_network(network, sizeof(network));
    bool hotspot = strcmp(info.mode, "access_point") == 0;
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"set_up\":");
    http_json_bool(out, room, &len, wireless_set_up());
    http_json_raw(out, room, &len, ",\"step\":");
    http_json_string(out, room, &len, setup_step_name(setup_step()));
    http_json_raw(out, room, &len, ",\"network\":");
    if (network[0] != '\0') {
        http_json_string(out, room, &len, network);
    }
    else {
        http_json_raw(out, room, &len, "null");
    }
    http_json_raw(out, room, &len, ",\"phone\":");
    http_json_bool(out, room, &len, hotspot && access_point_mode_addresses_given() > 0);
    http_json_raw(out, room, &len, ",\"hotspot\":");
    if (hotspot) {
        http_json_string(out, room, &len, info.hostname);
    }
    else {
        http_json_raw(out, room, &len, "null");
    }
    http_json_raw(out, room, &len, "}");
    api_send(reply, 200, room, len);
}


static void api_v1_get_setup(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    api_v1_write_setup(reply);
}


/*
 * PATCH /api/v1/setup {"step", "network"}: the page's step as it goes on (wifi, scale, motors, ready), with the
 * network chosen on the Wi-Fi step, so the unit's screen shows the same stage. Done is POST /api/v1/setup/done
 */
static void api_v1_patch_setup(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"step", "network"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 2)) {
        return;
    }
    char name[12] = "";
    char network[SETUP_NETWORK_MAX] = "";
    setup_step_t step;
    const http_json_member_t *member = api_member(members, count, "step");
    if (!api_text(reply, member, "step")) {
        return;
    }
    if (member == NULL || !http_json_string_value(member, name, sizeof(name)) || !setup_step_from_name(name, &step) ||
        step == SETUP_STEP_CODE || step == SETUP_STEP_DONE) {
        api_error(reply, 400, "not_a_choice", "step", "step: wifi, scale, motors, gate or ready (done: POST setup/done)",
                  NULL);
        return;
    }
    member = api_member(members, count, "network");
    if (member != NULL && member->kind != HTTP_JSON_NULL && !api_text(reply, member, "network")) {
        return;
    }
    if (member != NULL && member->kind != HTTP_JSON_NULL &&
        (!http_json_string_value(member, network, sizeof(network)) || network[0] == '\0')) {
        api_error(reply, 400, "out_of_range", "network", "network: its name, 1 to 31 bytes, or null", NULL);
        return;
    }
    setup_set_step(step, step == SETUP_STEP_WIFI ? network : NULL, ACTIVITY_BY_API);
    api_v1_write_setup(reply);
}


/*
 * POST /api/v1/setup/done {}: the set-up finished or skipped (ADR-008, gate 4): remembered, so it never opens by
 * itself again (a factory reset forgets it). Joined, the hotspot stops a moment after this reply; not joined, it stays
 */
static void api_v1_setup_done(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    bool hotspot_stays = false;
    const char *why = wireless_setup_done(ACTIVITY_BY_API, &hotspot_stays);
    if (why != NULL) {
        api_error(reply, 500, "failed", NULL, why, NULL);
        return;
    }
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"set_up\":true,\"hotspot\":");
    http_json_bool(out, room, &len, hotspot_stays);
    http_json_raw(out, room, &len, "}");
    api_send(reply, 200, room, len);
}


/*
    The commands' share of GET /api/v1/schema (gate 4): each action with its body's fields, in the shape of a
    resource's; each kind of state with what each value means; each event kind with what it carries. JSON as sent,
    one item a text, each well under a chunk (settings.c writes them one at a time). `refused_while` is the
    resources' words, and `no_purge_runs` for the cleanup's speed; the zero's rule is in its `about`.
*/
_Static_assert(MAX_PROFILE_CNT == 8, "the schema below gives the powder profiles' ids as 0 to 7");
_Static_assert(CHARGE_PROFILE_COUNT == 8, "the schema below gives the charge profiles' ids as 0 to 7");

#define API_V1_SCHEMA_CHARGE_FIELDS \
    "\"fields\":[{\"name\":\"charge_profile\",\"type\":\"integer\",\"min\":0,\"max\":7,\"about\":\"a charge " \
    "profile's id (GET /api/v1/charge_profiles): it is chosen, and brings its target and its powder\"}," \
    "{\"name\":\"target\",\"type\":\"number\",\"min\":0.001,\"max\":999.99,\"about\":\"in the scale's " \
    "unit; what the menu's digits can show: 0.01 to 999.99 at two decimal places, 0.001 to 99.999 at three " \
    "(settings/charge decimal_places). Written into the chosen charge profile\"},{\"name\":\"powder_profile\"," \
    "\"type\":\"integer\",\"min\":0,\"max\":7,\"about\":\"a powder profile's id (GET /api/v1/powder_profiles). " \
    "Written into the chosen charge profile\"}]"

static const char *const api_v1_schema_actions[] = {
    "{\"method\":\"POST\",\"path\":\"/api/v1/agent/hello\",\"fields\":[{\"name\":\"name\",\"type\":\"string\",\"min_length\":1,\"max_length\":16,\"about\":\"who you are, printable ASCII; without it, Claude-chan\"}],\"refused_while\":\"a_charge_runs\",\"kind\":\"agent\",\"about\":\"an agent says hello: the screen shows Claude-chan rising at its bottom right, a bubble over her saying '<name> is watching ya!', for 2 s. 409 busy while a charge runs: its screen is never covered. It changes nothing else; send it only when no person reads the screen for a test\",\"example\":{\"name\":\"Claude\"}}",
    "{\"method\":\"PATCH\",\"path\":\"/api/v1/charge\"," API_V1_SCHEMA_CHARGE_FIELDS ",\"refused_while\":\"in_throw\","
    "\"about\":\"what the next throw uses, any of the fields: the charge profile chosen, and the chosen one's "
    "target and powder, which the menu shows. Live: POST /api/v1/charge_profiles/save stores them\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/charge/start\"," API_V1_SCHEMA_CHARGE_FIELDS ","
    "\"refused_while\":\"a_job_runs\",\"about\":\"starts a charge (202); a charge profile given is chosen, and a "
    "target or a powder profile written into it, only if the start is taken. 409 busy also while a person has a "
    "screen open at the unit; 409 driver_fault; 409 no_scale when the stored make of scale is not in this build; 409 "
    "no_storage when the settings' EEPROM does not answer; 400 no_target when the charge profile has none\","
    "\"example\":{\"target\":30}}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/charge/stop\",\"fields\":[],\"refused_while\":\"never\","
    "\"about\":\"stops the charge (202), or 200 with nothing to stop; it acknowledges the charge's fault\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/purge/start\",\"fields\":[],\"refused_while\":\"a_job_runs\","
    "\"about\":\"starts a purge (202), at speed 0 until a PATCH gives one; 409 driver_fault\"}",
    "{\"method\":\"PATCH\",\"path\":\"/api/v1/purge\",\"fields\":[{\"name\":\"speed_rps\",\"type\":\"number\","
    "\"unit\":\"rev/s\",\"required\":true,\"about\":\"both tricklers; beyond plus or minus the lower of the two "
    "motors' max_speed_rps, turned at it: the reply gives the speed taken\"},"
    "{\"name\":\"time_s\",\"type\":\"number\",\"unit\":\"s\",\"min\":1,\"max\":600,"
    "\"about\":\"for at most this long, then the purge stops by itself; without it, until stopped. A client with no "
    "person at the unit gives a short time and sends the speed again while it wants it\"}],"
    "\"refused_while\":\"no_purge_runs\",\"about\":\"the purge's speed; 409 not_running when none runs, and in its "
    "fault, where the motors stay stopped until it is acknowledged\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/purge/stop\",\"fields\":[],\"refused_while\":\"never\","
    "\"about\":\"stops the purge (202), or 200 with nothing to stop; it acknowledges the purge's fault\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/stop\",\"fields\":[],\"refused_while\":\"never\","
    "\"about\":\"stops whatever job runs, or a start asked and not yet begun; never fails\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/calibration/start\",\"fields\":[{\"name\":\"part\",\"type\":"
    "\"choice\",\"choices\":["
    "{\"value\":\"cup\"},{\"value\":\"scale\"},{\"value\":\"powder\"}],\"required\":true},"
    "{\"name\":\"profile\",\"type\":"
    "\"integer\",\"about\":\"a powder's part: the profile calibrated, the powder in the hopper; without it, the one "
    "the charge uses\"}],\"refused_while\":\"a_job_runs\",\"about\":\"starts a part of the calibration (202), the "
    "empty cup on the scale first. 409 busy, 409 driver_fault, 409 no_scale (the stored make of scale is not in "
    "this build), 409 no_storage (the settings' EEPROM does not answer). The scale's and a powder's parts turn the "
    "tubes\","
    "\"example\":{\"part\":\"powder\",\"profile\":2}}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/calibration/answer\",\"fields\":[{\"name\":\"answer\","
    "\"type\":\"choice\",\"choices\":["
    "{\"value\":\"next\"},{\"value\":\"full\"},{\"value\":\"keep\"},{\"value\":\"done\"},"
    "{\"value\":\"go_on\"},{\"value\":\"save\"}],\"required\":true}],"
    "\"refused_while\":\"never\",\"about\":\"the person's answer at a step: next at cup_on, full at fill, keep "
    "at keep, done at empty and failed, go_on at paused, save at result (as /save, with its 409 not_kept). 409 "
    "not_now at another step, 409 not_running\","
    "\"example\":{\"answer\":\"next\"}}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/calibration/pour\",\"fields\":[{\"name\":\"turns\","
    "\"type\":\"number\",\"unit\":\"turns\",\"min\":-0.5,\"max\":0.5,\"required\":true}],\"refused_while\":"
    "\"never\",\"about\":\"while the cup is filled, the coarse tube turned at least these turns from now, back "
    "below 0: a turn under way the same way is extended to them, never added to, so it stops within half a turn of "
    "the last ask (the knob's detent is a quarter turn, right forward and left back); 409 not_filling at another "
    "step\",\"example\":{\"turns\":0.5}}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/calibration/save\",\"fields\":[],\"refused_while\":\"never\","
    "\"about\":\"keeps and stores the records found, at the result step: the scale's into settings/scale, a "
    "powder's least speeds into its profile; the part then ends. All or nothing: 409 not_kept when a setting "
    "refuses one, its message the setting's own refusal, nothing kept. 409 not_now at another step\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/calibration/stop\",\"fields\":[],\"refused_while\":\"never\","
    "\"about\":\"stops the calibration (202), or 200 with nothing to stop; what it found and did not keep is "
    "discarded\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/scale/zero\",\"fields\":[],\"about\":\"asks the scale to zero, not "
    "that it did. Taken with no job, in a purge and in a fault; in zeroing only while the weight is within 5 times "
    "zero_mean_margin of zero (409 weight_off_zero, with the weight); 409 busy while the charge pours or waits for the "
    "cup; 501 not_supported where the make cannot (GET /api/v1/scale, actions)\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/wifi/scan\",\"fields\":[],\"refused_while\":\"never\","
    "\"about\":\"scans for networks twice, merged by name (202, with GET /api/v1/wifi/networks's reply): scanning until "
    "they end, some 2 s. 409 busy while a scan or a join runs\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/wifi/join\",\"fields\":[{\"name\":\"ssid\",\"type\":\"string\","
    "\"min_length\":1,\"max_length\":31,\"about\":\"the network's name\"},{\"name\":\"password\",\"type\":\"string\","
    "\"max_length\":63,\"about\":\"its key, 8 to 63 bytes with security; never sent back\"},{\"name\":\"auth\","
    "\"type\":\"choice\",\"choices\":["
    "{\"value\":\"open\"},{\"value\":\"wpa_tkip\"},{\"value\":\"wpa2_aes\"},"
    "{\"value\":\"wpa2_mixed\"}],\"about\":\"its security, as "
    "the networks name it; wpa2_mixed without it\"}],\"refused_while\":\"never\",\"about\":\"the set-up's join (202, "
    "with GET /api/v1/network's reply, its station joining): the unit stays its own hotspot meanwhile, so the page "
    "that asked it reads the end in the station: joined (the network stored and in effect, no restart) or failed "
    "with its reason (wrong_password, timeout, failed; nothing stored). 409 not_on_hotspot when the unit is on its "
    "network, which a join would leave; 409 busy while a scan or a join runs\",\"example\":{\"ssid\":\"Smith home\","
    "\"password\":\"its password\",\"auth\":\"wpa2_mixed\"}}",
    "{\"method\":\"PATCH\",\"path\":\"/api/v1/setup\",\"fields\":[{\"name\":\"step\",\"type\":\"choice\","
    "\"choices\":["
    "{\"value\":\"wifi\"},{\"value\":\"scale\"},{\"value\":\"motors\"},{\"value\":\"gate\"},"
    "{\"value\":\"ready\"}],\"about\":\"the step the page is on\"},{\"name\":\"network\","
    "\"type\":\"string\",\"max_length\":31,\"about\":\"on the Wi-Fi step, the network chosen, or null\"}],"
    "\"refused_while\":\"never\",\"about\":\"the set-up's step as the page goes on (200, GET /api/v1/setup's reply): "
    "the unit keeps it, so its screen shows the same stage and a page that lost the hotspot reads where it is; a "
    "setup step event. Done is POST /api/v1/setup/done\",\"example\":{\"step\":\"wifi\",\"network\":\"Smith home\"}}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/setup/done\",\"fields\":[],\"refused_while\":\"never\",\"about\":\"the "
    "set-up finished or skipped (200, {set_up, hotspot}): remembered, so the portal never opens it by itself again (a "
    "factory reset forgets it). Joined, the hotspot stops a moment after the reply (hotspot false) and the unit is on "
    "its network alone; not joined, the hotspot stays\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/update/start\",\"fields\":[{\"name\":\"download\","
    "\"type\":\"boolean\",\"about\":\"true: the job fetches the release the poll found itself (found in GET "
    "/api/v1/update), checks it and installs it, as the offer's Install at the screen does\"}],"
    "\"refused_while\":\"a_job_runs\",\"about\":\"starts a firmware update (202): the menu takes it and it holds the "
    "screen; then PUT the image, unless it downloads. 409 busy also while a person has a screen open at the unit or a "
    "poll runs; 409 not_found for a download with nothing found\",\"example\":{\"download\":true}}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/update/check\",\"fields\":[],\"refused_while\":\"never\","
    "\"about\":\"polls the update's source now (202): GET /api/v1/update's poll and found say what came of it. It also "
    "polls once each start, when the station joins. 409 busy while a poll or the update runs; 409 no_network on the "
    "unit's own access point\"}",
    "{\"method\":\"PUT\",\"path\":\"/api/v1/update/image\",\"fields\":[],\"refused_while\":\"never\","
    "\"about\":\"the update image (app.bin of the image GET /api/v1/update takes), application/octet-stream: written "
    "into the free slot as it comes, then checked whole (200, ready). 409 not_running unless receiving; 413 too_large; "
    "400 not_an_image, wrong_chip, wrong_board, not_an_update, not_newer, wrong_slot or hash_mismatch, which end the "
    "job with nothing installed\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/update/install\",\"fields\":[],\"refused_while\":\"never\","
    "\"about\":\"restarts into a trial of the image (202); the unit comes back on it, confirmed once on its network, "
    "or on the one before. 409 not_ready unless ready\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/update/stop\",\"fields\":[],\"refused_while\":\"never\","
    "\"about\":\"stops the update (202), or 200 with nothing to stop; the image written is never booted\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/system/restart\",\"fields\":[],\"refused_while\":\"a_job_runs\","
    "\"about\":\"restarts the unit once the reply is out (202)\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/system/factory_reset\",\"fields\":[{\"name\":\"confirm\",\"type\":\"choice\","
    "\"choices\":[{\"value\":\"factory_reset\",\"label\":\"Factory reset\"}],\"required\":true}],\"refused_while\":\"a_job_runs\","
    "\"about\":\"erases the stored settings and restarts (202): the unit then leaves the network and comes back as "
    "its own access point, with the same id and host name (the id is the chip's). 400 confirm_missing without the confirmation; 409 on_trial "
    "while an update runs on trial; 409 no_storage when the settings' EEPROM does not answer\","
    "\"example\":{\"confirm\":\"factory_reset\"}}",
};

// --- An action's usage (ADR-008, gate 2): a GET of an action's path gives its description from the schema, with an
// example body where the schema has none ({}), and where to read the rest. One description, three readers: the
// schema, the index, the action's own GET

static bool api_v1_action_usage(const char *path, char *out, size_t room, size_t *len) {
    char needle[80];
    snprintf(needle, sizeof(needle), "\"path\":\"%s\"", path);
    const char *item;
    for (size_t idx = 0; (item = api_v1_schema_item(API_V1_SCHEMA_ACTIONS, idx)) != NULL; idx += 1) {
        if (strstr(item, needle) == NULL) {
            continue;
        }
        http_json_raw(out, room, len, "{\"usage\":");
        if (strstr(item, "\"example\"") == NULL && strstr(item, "\"fields\":[]") != NULL) {
            // A body of {}: said so, the item's closing brace replaced
            size_t item_len = strlen(item);
            char head[16];
            for (size_t done = 0; done + 1 < item_len; done += sizeof(head) - 1) {
                size_t part = item_len - 1 - done < sizeof(head) - 1 ? item_len - 1 - done : sizeof(head) - 1;
                memcpy(head, item + done, part);
                head[part] = '\0';
                http_json_raw(out, room, len, head);
            }
            http_json_raw(out, room, len, ",\"example\":{}}");
        }
        else {
            http_json_raw(out, room, len, item);
        }
        http_json_raw(out, room, len, ",\"see\":\"/api/v1/schema\"}");
        return true;
    }
    return false;
}


static void api_v1_usage(const http_server_request_t *request, http_server_reply_t *reply) {
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    if (api_v1_action_usage(request->path, out, room, &len) || settings_action_usage(request->path, out, room, &len)) {
        api_send(reply, 200, room, len);
    }
}


// GET /api/v1/debug/routes: every route the server holds, for api_check's "every route in the index" (not part of v1)
static bool api_v1_routes_more(void *ctx, char *buf, size_t room, size_t *len) {
    int *next = ctx;
    *len = 0;
    if (*next == 0) {
        http_json_raw(buf, room, len, "{\"routes\":[");
    }
    http_server_method_t method;
    const char *path;
    while (http_server_route_at(*next, &method, &path)) {
        size_t mark = *len;
        http_json_raw(buf, room, len, *next > 0 ? ",[" : "[");
        http_json_string(buf, room, len, http_server_method_name(method));
        http_json_raw(buf, room, len, ",");
        http_json_string(buf, room, len, path);
        http_json_raw(buf, room, len, "]");
        if (!http_json_fits(room, *len)) {
            *len = mark;
            buf[mark] = '\0';
            return true;
        }
        *next += 1;
    }
    http_json_raw(buf, room, len, "]}");
    return false;
}


static void api_v1_get_routes(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    int *next = http_server_reply_context(reply, sizeof(int));
    *next = 0;
    http_server_reply_stream(reply, 200, "application/json", api_v1_routes_more, next);
}


// --- The gate set up by watching it (ADR-020, gate 4; gate_walk.h): a job, its routes the API's when a gate is
// handed over. Its step in the screen's words is its view (GET /api/v1/gate/walk/view)

static void reply_gate_walk(http_server_reply_t *reply, int status) {
    gate_walk_status_t walk;
    gate_walk_get_status(&walk);
    size_t room;
    char *out = http_server_reply_buffer(reply, &room);
    size_t len = 0;
    http_json_raw(out, room, &len, "{\"state\":");
    http_json_string(out, room, &len, walk.running ? "running" : (walk.starting ? "starting" : "idle"));
    http_json_raw(out, room, &len, ",\"part\":");
    write_name_or_null(out, room, &len, walk.part);
    http_json_raw(out, room, &len, ",\"step\":");
    write_name_or_null(out, room, &len, walk.step);
    http_json_raw(out, room, &len, ",\"by\":");
    write_name_or_null(out, room, &len, walk.running ? activity_by_name(walk.by) : NULL);
    http_json_raw(out, room, &len, ",\"positions\":");
    if (walk.running && isfinite(walk.position[0]) && isfinite(walk.position[1])) {
        http_json_raw(out, room, &len, "[");
        http_json_float(out, room, &len, roundf(walk.position[0] * 10.0f) / 10.0f);
        http_json_raw(out, room, &len, ",");
        http_json_float(out, room, &len, roundf(walk.position[1] * 10.0f) / 10.0f);
        http_json_raw(out, room, &len, "]");
    }
    else {
        http_json_raw(out, room, &len, "null");
    }
    http_json_raw(out, room, &len, ",\"trying\":");
    if (walk.trying > 0) {
        http_json_raw(out, room, &len, "{\"round\":");
        http_json_integer(out, room, &len, walk.trying);
        http_json_raw(out, room, &len, ",\"of\":");
        http_json_integer(out, room, &len, GATE_WALK_TRY_ROUNDS);
        http_json_raw(out, room, &len, "}");
    }
    else {
        http_json_raw(out, room, &len, "null");
    }
    http_json_raw(out, room, &len, "}");
    api_send(reply, status, room, len);
}


static void api_v1_get_gate_walk(const http_server_request_t *request, http_server_reply_t *reply) {
    (void) request;
    reply_gate_walk(reply, 200);
}


// POST /api/v1/gate/walk/start: {} or {"part": "walk"}, or {"part": "check"}: the plugs' check (gate 5)
static void api_v1_gate_walk_start(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"part"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 1)) {
        return;
    }
    const http_json_member_t *member = api_member(members, count, "part");
    char part[16] = "walk";
    if (!api_text(reply, member, "part")) {
        return;
    }
    if (member != NULL && (!http_json_string_value(member, part, sizeof(part)) ||
                           job_steps_flow(&gate_walk_job, part) == NULL)) {
        api_error(reply, 400, "not_a_choice", "part", "part is walk or check", NULL);
        return;
    }
    switch (gate_walk_request_start(part, ACTIVITY_BY_API)) {
        case GATE_WALK_START_OK:
            reply_gate_walk(reply, 202);
            return;
        case GATE_WALK_START_OFF:
            api_error(reply, 409, "gate_disabled", NULL, "the gate is off in its settings: turn on enable first", NULL);
            return;
        case GATE_WALK_START_NO_STORAGE:
            api_no_storage(reply);
            return;
        default:
            api_busy(reply, "another job runs, a start is asked already, or a person has a screen open at the unit");
            return;
    }
}


// POST /api/v1/gate/walk/answer: {"answer": "continue"|"keep"|"try"|"save"}, the step's own
static void api_v1_gate_walk_answer(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"answer"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 1)) {
        return;
    }
    const http_json_member_t *member = api_member(members, count, "answer");
    char word[16] = "";
    if (!api_text(reply, member, "answer")) {
        return;
    }
    if (member == NULL || !http_json_string_value(member, word, sizeof(word))) {
        api_error(reply, 400, "wrong_type", "answer", "answer is a word, and is given", NULL);
        return;
    }
    char why[128];
    switch (gate_walk_job.answer(word, ACTIVITY_BY_API, why, sizeof(why))) {
        case JOB_ANSWER_OK:
            reply_gate_walk(reply, 200);
            return;
        case JOB_ANSWER_NO_JOB:
            api_error(reply, 409, "not_running", NULL, "the gate is not being set up: start it first", NULL);
            return;
        case JOB_ANSWER_REFUSED:
            api_error(reply, 409, "not_kept", NULL, why, NULL);
            return;
        default:
            api_error(reply, 409, "not_now", "answer", "not an answer at this step: read its view", NULL);
            return;
    }
}


// POST /api/v1/gate/walk/move: {"to": 63.5}, the shutter toward a position, or {"steps": -1}, detents from where it is
static void api_v1_gate_walk_move(const http_server_request_t *request, http_server_reply_t *reply) {
    static const char *const allowed[] = {"to", "steps"};
    http_json_member_t members[HTTP_JSON_MEMBERS_MAX];
    size_t count;
    if (!api_body(request, reply, members, &count) || !api_only(reply, members, count, allowed, 2)) {
        return;
    }
    const http_json_member_t *to = api_member(members, count, "to");
    const http_json_member_t *steps = api_member(members, count, "steps");
    double value;
    if ((to == NULL) == (steps == NULL)) {
        api_error(reply, 400, "wrong_type", NULL, "give to, a position, or steps, detents: one of them", NULL);
        return;
    }
    if (!http_json_number_value(to != NULL ? to : steps, &value) ||
        (steps != NULL && value != (double) (int) value)) {
        api_error(reply, 400, "wrong_type", to != NULL ? "to" : "steps",
                  to != NULL ? "to is a position, 0 to 100" : "steps is a whole number of detents", NULL);
        return;
    }
    if (to != NULL && (value < GATE_POSITION_MIN || value > GATE_POSITION_MAX)) {
        api_error(reply, 400, "out_of_range", "to", "to is 0 to 100 % of the servo's travel", "\"min\":0,\"max\":100");
        return;
    }
    bool moved = to != NULL ? gate_walk_move_to((float) value) : gate_walk_move_steps((int) value);
    if (!moved) {
        api_error(reply, 409, "not_now", NULL, "a shutter is moved only while its end is being set", NULL);
        return;
    }
    reply_gate_walk(reply, 200);
}


static void api_v1_gate_walk_stop(const http_server_request_t *request, http_server_reply_t *reply) {
    if (!api_empty(request, reply)) {
        return;
    }
    reply_gate_walk(reply, activity_request_stop(ACTIVITY_GATE_WALK, ACTIVITY_BY_API) ? 202 : 200);
}


// The gate's action and its states, in the schema when a gate is handed over (gate_present())
static const char *const api_v1_schema_gate_actions[] = {
    "{\"method\":\"PATCH\",\"path\":\"/api/v1/gate\",\"fields\":[{\"name\":\"ratio\",\"type\":\"number\",\"min\":0,"
    "\"max\":1,\"required\":true,\"about\":\"0 open, 1 closed\"}],\"refused_while\":\"in_throw\","
    "\"about\":\"moves the servo gate; 409 gate_disabled when it is off in settings/gate, 409 busy while it is set "
    "up\"}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/gate/walk/start\",\"fields\":[{\"name\":\"part\",\"type\":"
    "\"choice\",\"choices\":[{\"value\":\"walk\"},{\"value\":\"check\"}],\"required\":false}],"
    "\"refused_while\":\"a_job_runs\",\"kind\":\"job\",\"about\":\"sets the gate up by watching it (ADR-020): "
    "walk, the four ends and the speeds; check, whether the plugs match the ends stored. The servos let go first; 409 "
    "gate_disabled while it is not fitted\",\"example\":{\"part\":\"walk\"}}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/gate/walk/answer\",\"fields\":[{\"name\":\"answer\",\"type\":"
    "\"choice\",\"choices\":[{\"value\":\"continue\"},{\"value\":\"keep\"},{\"value\":\"try\"},{\"value\":"
    "\"save\"},{\"value\":\"closed\"},{\"value\":\"opened\"},{\"value\":\"differ\"},{\"value\":\"done\"},"
    "{\"value\":\"swap\"},{\"value\":\"set_up\"}],\"required\":true}],\"refused_while\":\"never\",\"kind\":\"job\",\"about\":\"the person's "
    "answer at its step, as its view says it: 409 not_now at another\",\"example\":{\"answer\":\"keep\"}}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/gate/walk/move\",\"fields\":[{\"name\":\"to\",\"type\":"
    "\"number\",\"min\":0,\"max\":100,\"required\":false},{\"name\":\"steps\",\"type\":\"integer\","
    "\"required\":false}],\"refused_while\":\"never\",\"kind\":\"job\",\"about\":\"while an end is set: its "
    "shutter alone toward a position, or by detents of 0.5 from where it is, at 25 % a second at most; one of the "
    "two\",\"example\":{\"to\":63.5}}",
    "{\"method\":\"POST\",\"path\":\"/api/v1/gate/walk/stop\",\"fields\":[],\"refused_while\":\"never\","
    "\"kind\":\"job\",\"about\":\"ends it: what it wrote put back as it found it, the servos let go; never "
    "fails\"}",
};
static const char *const api_v1_schema_gate_states[] = {
    "\"gate\":[{\"value\":\"open\"},{\"value\":\"closed\"},{\"value\":\"partial\"},{\"value\":\"held\",\"about\":"
    "\"the menu's Disable: the servo is moved no more and stays at its last ratio until charge mode moves it\"},"
    "{\"value\":\"disabled\",\"about\":\"off in settings/gate: charge mode does not use it\"}]",
    "\"gate_walk\":[{\"value\":\"by_hand\",\"about\":\"the servos let go: the gate set half open by hand, "
    "then continue\"},{\"value\":\"shutter0_close\"},{\"value\":\"shutter0_open\"},{\"value\":"
    "\"shutter1_close\"},{\"value\":\"shutter1_open\",\"about\":\"an end: its shutter moved (POST move), "
    "then keep\"},{\"value\":\"speeds\",\"about\":\"the gate tried at settings/gate's speeds: try, then "
    "save\"},{\"value\":\"moving\",\"about\":\"the check: both shutters a little toward closed, then let "
    "go\"},{\"value\":\"which\",\"about\":\"the check: closed, opened or differ, as the person saw them "
    "go\"},{\"value\":\"match\",\"about\":\"the plugs match the ends stored: done\"},{\"value\":"
    "\"swapped\",\"about\":\"swap: each shutter's ends given to the other and stored, then checked again\"},"
    "{\"value\":\"differ\",\"about\":\"set_up: on into the walk, which finds all four ends\"}]",
};


static const char *const api_v1_schema_states[] = {
    "\"activity\":[{\"value\":\"none\",\"about\":\"no job: the menu's forms\"},{\"value\":\"charge\"},"
    "{\"value\":\"purge\"},{\"value\":\"view\",\"about\":\"never reported since ADR-010 (a job takes the screen "
    "from any page); kept as a name of v1\"},{\"value\":\"update\","
    "\"about\":\"a firmware update (ADR-004)\"},{\"value\":\"calibration\",\"about\":\"a part of the "
    "calibration (ADR-009)\"},{\"value\":\"gate_walk\",\"about\":\"the servo gate set up by watching it "
    "(ADR-020)\"}]",
    "\"calibration\":[{\"value\":\"cup_on\",\"about\":\"the empty cup to be put on the scale: answer "
    "next\"},{\"value\":\"zeroing\"},{\"value\":\"fill\",\"about\":\"the cup filled a pour at a time (POST pour; "
    "the knob at the unit): answer full\"},{\"value\":\"keep\",\"about\":\"the capacity found: answer keep\"},"
    "{\"value\":\"empty\",\"about\":\"the cup to be emptied and put back: answer done\"},{\"value\":"
    "\"running\"},{\"value\":\"paused\",\"about\":\"a run would pass the cup's capacity: empty it, put it "
    "back, answer go_on\"},{\"value\":\"result\",\"about\":\"the records found: save, or stop to "
    "discard\"},{\"value\":\"failed\",\"about\":\"what failed, in failure: answer done; nothing is "
    "retried\"}]",
    "\"update\":[{\"value\":\"idle\"},{\"value\":\"starting\",\"about\":\"asked, and the menu has not begun it "
    "yet\"},{\"value\":\"receiving\",\"about\":\"the image is taken into the free slot\"},{\"value\":\"checking\",\"about\":\"all of the image in: its SHA-256, its board and its seal checked\"},{\"value\":\"ready\","
    "\"about\":\"the image is whole and checked: install, or stop\"},{\"value\":\"installing\",\"about\":\"the "
    "restart into its trial is under way\"},{\"value\":\"ending\",\"about\":\"ended: the screen is given back, "
    "and a start is taken again once it is idle\"}]",
    "\"charge\":[{\"value\":\"idle\"},{\"value\":\"starting\",\"about\":\"asked, and the menu has not begun it "
    "yet\"},{\"value\":\"zeroing\",\"about\":\"a throw waits for the scale to read zero, steady\"},"
    "{\"value\":\"charging\",\"about\":\"a throw pours to the target\"},{\"value\":\"waiting_for_cup_removal\","
    "\"about\":\"the throw's verdict is given: the cup is to be lifted\"},{\"value\":\"waiting_for_cup_return\","
    "\"about\":\"the cup is away; the next throw begins when it is back\"},{\"value\":\"fault\",\"about\":\"the "
    "charge ended on a fault (last.reason) and waits for a stop or a press to acknowledge it\"}]",
    "\"purge\":[{\"value\":\"idle\"},{\"value\":\"starting\",\"about\":\"asked, and the menu has not begun it "
    "yet\"},{\"value\":\"running\"},{\"value\":\"fault\",\"about\":\"ended on a driver's fault, waiting for a stop or "
    "a press\"}]",
    "\"driver\":[{\"value\":\"ok\"},{\"value\":\"absent\",\"about\":\"the driver does not answer on its serial "
    "line\"},{\"value\":\"short\"},{\"value\":\"hot\"},{\"value\":\"reset\",\"about\":\"the driver restarted and "
    "lost its set-up\"},{\"value\":\"supply\",\"about\":\"its motor supply is too low\"}]",
};

static const char *const api_v1_schema_events[] = {
    "{\"source\":\"charge\",\"kind\":\"started\",\"carries\":[\"by\",\"target\",\"powder_profile\","
    "\"charge_profile\"],"
    "\"about\":\"by: button, api, console\"}",
    "{\"source\":\"charge\",\"kind\":\"stopped\",\"carries\":[\"by\",\"reason\"],\"about\":\"by: button, api, "
    "console, or unit when it ended itself; reason: stopped, fault\"}",
    "{\"source\":\"throw\",\"kind\":\"started\",\"carries\":[\"throw\",\"target\",\"powder_profile\","
    "\"charge_profile\"],"
    "\"about\":\"throw: its number, from 1 at each start of the unit\"}",
    "{\"source\":\"throw\",\"kind\":\"paused\",\"carries\":[\"throw\",\"pause\"],\"about\":\"no reading for 3 of the "
    "scale's intervals; pause: its number in the throw\"}",
    "{\"source\":\"throw\",\"kind\":\"resumed\",\"carries\":[\"throw\",\"weight\"],\"about\":\"weight: the settled "
    "weight it went on from\"}",
    "{\"source\":\"throw\",\"kind\":\"finished\",\"carries\":[\"throw\",\"result\",\"weight\",\"elapsed_s\"],"
    "\"about\":\"the verdict; result: good, under, over\"}",
    "{\"source\":\"throw\",\"kind\":\"ended\",\"carries\":[\"throw\",\"reason\",\"motor\",\"fault\"],\"about\":\"a "
    "throw cut short; reason: stopped, scale_no_reading, scale_unsteady, scale_unreliable, driver_fault, fault (the "
    "fine tube starved of powder, or no memory for the throw); motor and fault only with driver_fault\"}",
    "{\"source\":\"purge\",\"kind\":\"started\",\"carries\":[\"by\"]}",
    "{\"source\":\"purge\",\"kind\":\"stopped\",\"carries\":[\"by\",\"reason\"],\"about\":\"reason: stopped, time "
    "(its time ran out: by the unit), fault\"}",
    "{\"source\":\"calibration\",\"kind\":\"started\",\"carries\":[\"part\",\"by\"]}",
    "{\"source\":\"calibration\",\"kind\":\"paused\",\"carries\":[\"part\"],\"about\":\"a run would pass "
    "the cup's capacity\"}",
    "{\"source\":\"calibration\",\"kind\":\"resumed\",\"carries\":[\"part\"]}",
    "{\"source\":\"calibration\",\"kind\":\"finished\",\"carries\":[\"part\"],\"about\":\"the records "
    "found: GET /api/v1/calibration, result\"}",
    "{\"source\":\"calibration\",\"kind\":\"stored\",\"carries\":[\"part\"],\"about\":\"the records "
    "kept and stored\"}",
    "{\"source\":\"calibration\",\"kind\":\"stopped\",\"carries\":[\"part\",\"by\",\"reason\"],"
    "\"about\":\"reason: finished, stopped, failed, fault\"}",
    "{\"source\":\"gate_walk\",\"kind\":\"started\",\"carries\":[\"part\",\"by\"],\"about\":\"the gate set up by "
    "watching it (ADR-020), where the build carries a gate\"}",
    "{\"source\":\"gate_walk\",\"kind\":\"stored\",\"carries\":[\"part\"],\"about\":\"settings/gate stored at the walk's "
    "Save, or the ends swapped at the check's Swap\"}",
    "{\"source\":\"gate_walk\",\"kind\":\"stopped\",\"carries\":[\"part\",\"by\",\"reason\"],\"about\":\"reason: "
    "finished (saved, or the check ended), stopped (what the walk wrote put back), failed (its settings not "
    "copied)\"}",
    "{\"source\":\"motors\",\"kind\":\"fault\",\"carries\":[\"motor\",\"fault\"],\"about\":\"a driver's fault "
    "appeared; motor: coarse, fine; fault: as the driver states\"}",
    "{\"source\":\"motors\",\"kind\":\"cleared\",\"carries\":[\"motor\",\"fault\"],\"about\":\"fault: the one that "
    "cleared\"}",
    "{\"source\":\"system\",\"kind\":\"started\",\"carries\":[\"firmware\"],\"about\":\"the unit started; the first "
    "event after each start\"}",
    "{\"source\":\"update\",\"kind\":\"started\",\"carries\":[\"by\"]}",
    "{\"source\":\"update\",\"kind\":\"stopped\",\"carries\":[\"by\",\"reason\",\"code\"],\"about\":\"reason: "
    "stopped, refused (with the refusal's code), time\"}",
    "{\"source\":\"update\",\"kind\":\"received\",\"carries\":[\"version\"],\"about\":\"the image is whole and "
    "checked\"}",
    "{\"source\":\"update\",\"kind\":\"installing\",\"carries\":[\"version\"]}",
    "{\"source\":\"update\",\"kind\":\"confirmed\",\"carries\":[\"version\",\"reset\"],\"about\":\"after the restart, "
    "the image tried confirmed itself once on its network; reset: the settings it reset to their defaults, by name\"}",
    "{\"source\":\"update\",\"kind\":\"back\",\"carries\":[\"version\",\"reason\"],\"about\":\"after the restart, the "
    "image tried was left, and the one before runs; reason: did_not_start, no_network, not_confirmed, power_cut\"}",
    "{\"source\":\"update\",\"kind\":\"found\",\"carries\":[\"version\"],\"about\":\"the poll found a newer release, "
    "now offered: GET /api/v1/update, found\"}",
    "{\"source\":\"setting\",\"kind\":\"changed\",\"carries\":[\"by\",\"path\"],\"about\":\"a settings resource "
    "or a powder written, and what it holds changed: read path again. One for each resource written, never for a "
    "write that changed nothing; by: button (the menu), api, console\"}",
    "{\"source\":\"setting\",\"kind\":\"stored\",\"carries\":[\"by\",\"path\"],\"about\":\"what was written stored "
    "where it was not; path: the save's, so every resource stored by it is saved again\"}",
    "{\"source\":\"setup\",\"kind\":\"step\",\"carries\":[\"step\",\"by\"],\"about\":\"the set-up went on to a step "
    "(code, wifi, scale, motors, gate, ready, done): read GET /api/v1/setup; the unit's screen shows the same stage\"}",
    "{\"source\":\"wifi\",\"kind\":\"joining\",\"carries\":[],\"about\":\"the set-up's join began: GET "
    "/api/v1/network's station names the network\"}",
    "{\"source\":\"wifi\",\"kind\":\"joined\",\"carries\":[],\"about\":\"the set-up's join joined: the network "
    "stored and in effect, its address in GET /api/v1/network's station\"}",
    "{\"source\":\"wifi\",\"kind\":\"not_joined\",\"carries\":[\"reason\"],\"about\":\"the set-up's join did not "
    "join, nothing stored; reason: wrong_password, timeout, failed\"}",
};


// A throw's record, GET /api/v1/charge/throws (ADR-016, gate 1): each field. Weights in the scale's unit; a figure
// the throw did not reach is null
static const char *const api_v1_schema_throw[] = {
    "{\"name\":\"throw\",\"about\":\"its number, as the throw's events carry it: from 1 at each start\"}",
    "{\"name\":\"at_ms\",\"about\":\"when its verdict was read, or it ended: the unit's clock, as now_ms\"}",
    "{\"name\":\"simulated\",\"about\":\"thrown with the simulated scale: never tune on it\"}",
    "{\"name\":\"charge_profile\"},{\"name\":\"powder_profile\"},{\"name\":\"target\"}",
    "{\"name\":\"result\",\"about\":\"good, under, over; none when it ended short\"}",
    "{\"name\":\"reason\",\"about\":\"finished, or why it ended short: as the throw's ended event\"}",
    "{\"name\":\"weight\",\"about\":\"the verdict's; ended short, the reading at its end\"}",
    "{\"name\":\"elapsed_s\",\"about\":\"the whole pour, from its start after the zero\"}",
    "{\"name\":\"coarse_s\",\"about\":\"from the pour's start to the coarse tube's stop\"}",
    "{\"name\":\"fine_s\",\"about\":\"the fine tube's part: from the coarse tube's stop to the fine stop\"}",
    "{\"name\":\"coarse_stop\",\"about\":\"at the coarse tube's stop: weight, the reading; rps, its speed just "
    "before\"}",
    "{\"name\":\"fine_stop\",\"about\":\"at the fine stop: weight, the reading; rps, the fine tube's speed just "
    "before\"}",
    "{\"name\":\"fall\",\"about\":\"weight less fine_stop's reading: what landed after the fine stop\"}",
    "{\"name\":\"pauses\",\"about\":\"for want of readings\"}",
    "{\"name\":\"gains\",\"about\":\"coarse and fine kp, ki, kd it was thrown on; by: profile, or auto_tune (the "
    "auto-tuner's trial, in no settings resource)\"}",
    "{\"name\":\"coarse_threshold\"},{\"name\":\"fine_threshold\"},{\"name\":\"forecast\"},{\"name\":\"auto_tune\"},"
    "{\"name\":\"backoff\",\"about\":\"the charge's settings it was thrown on\"}",
};


// A part's items, then the gate's where one is handed over
static const char *api_v1_schema_item_of(const char *const *items, size_t count, const char *const *gate_items,
                                         size_t gate_count, size_t idx) {
    if (idx < count) {
        return items[idx];
    }
    idx -= count;
    return gate_present() && idx < gate_count ? gate_items[idx] : NULL;
}


const char *api_v1_schema_item(api_v1_schema_part_t part, size_t idx) {
    switch (part) {
        case API_V1_SCHEMA_ACTIONS:
            return api_v1_schema_item_of(api_v1_schema_actions, ARRAY_COUNT(api_v1_schema_actions),
                                         api_v1_schema_gate_actions, ARRAY_COUNT(api_v1_schema_gate_actions), idx);
        case API_V1_SCHEMA_STATES:
            return api_v1_schema_item_of(api_v1_schema_states, ARRAY_COUNT(api_v1_schema_states),
                                         api_v1_schema_gate_states, ARRAY_COUNT(api_v1_schema_gate_states), idx);
        case API_V1_SCHEMA_THROW:
            return idx < ARRAY_COUNT(api_v1_schema_throw) ? api_v1_schema_throw[idx] : NULL;
        case API_V1_SCHEMA_EVENTS:
        default:
            return idx < sizeof(api_v1_schema_events) / sizeof(api_v1_schema_events[0]) ?
                   api_v1_schema_events[idx] : NULL;
    }
}


bool api_v1_commands_init(void) {
    bool ok = true;
    ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/charge", api_v1_get_charge);
    ok = ok && http_server_add_route(HTTP_SERVER_PATCH, "/api/v1/charge", api_v1_patch_charge);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/charge/start", api_v1_charge_start);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/charge/stop", api_v1_charge_stop);
    ok = ok && http_server_add_route_query(HTTP_SERVER_GET, "/api/v1/charge/throws", api_v1_get_throws, "after,wait");
    ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/purge", api_v1_get_purge);
    ok = ok && http_server_add_route(HTTP_SERVER_PATCH, "/api/v1/purge", api_v1_patch_purge);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/purge/start", api_v1_purge_start);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/purge/stop", api_v1_purge_stop);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/stop", api_v1_stop);
    ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/calibration", api_v1_get_calibration);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/calibration/start", api_v1_calibration_start);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/calibration/answer", api_v1_calibration_answer);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/calibration/pour", api_v1_calibration_pour);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/calibration/save", api_v1_calibration_save);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/calibration/stop", api_v1_calibration_stop);
    ok = ok && api_v1_job_routes();
    ok = ok && http_server_add_route_query(HTTP_SERVER_GET, "/api/v1/events", api_v1_get_events, "after,wait");
    ok = ok && http_server_add_route_query(HTTP_SERVER_GET, "/api/v1/events/stream", api_v1_get_events_stream, "after");
    ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/debug/routes", api_v1_get_routes);
    http_server_set_usage(api_v1_usage);
    ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/scale", api_v1_get_scale);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/scale/zero", api_v1_scale_zero);
    if (gate_present()) {
        ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/gate", api_v1_get_gate);
        ok = ok && http_server_add_route(HTTP_SERVER_PATCH, "/api/v1/gate", api_v1_patch_gate);
        ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/gate/walk", api_v1_get_gate_walk);
        ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/gate/walk/start", api_v1_gate_walk_start);
        ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/gate/walk/answer", api_v1_gate_walk_answer);
        ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/gate/walk/move", api_v1_gate_walk_move);
        ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/gate/walk/stop", api_v1_gate_walk_stop);
    }
    ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/motors", api_v1_get_motors);
    ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/system", api_v1_get_system);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/system/restart", api_v1_system_restart);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/system/factory_reset", api_v1_system_factory_reset);
    // The owner's hello for agents: listed since ADR-008's gate 2, an action of the kind agent
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/agent/hello", api_v1_agent_hello);
    // The web's PIN (ADR-016, gate 3): the guard every write passes
    http_server_set_write_guard(api_v1_pin_guard);
    ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/network", api_v1_get_network);
    ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/wifi/networks", api_v1_get_networks);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/wifi/scan", api_v1_wifi_scan);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/wifi/join", api_v1_wifi_join);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/setup/done", api_v1_setup_done);
    ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/setup", api_v1_get_setup);
    ok = ok && http_server_add_route(HTTP_SERVER_PATCH, "/api/v1/setup", api_v1_patch_setup);
    ok = ok && http_server_add_route(HTTP_SERVER_GET, "/api/v1/update", api_v1_get_update);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/update/start", api_v1_update_start);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/update/check", api_v1_update_check);
    ok = ok && http_server_add_upload(HTTP_SERVER_PUT, "/api/v1/update/image", &api_v1_update_image);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/update/install", api_v1_update_install);
    ok = ok && http_server_add_route(HTTP_SERVER_POST, "/api/v1/update/stop", api_v1_update_stop);
    return ok;
}
