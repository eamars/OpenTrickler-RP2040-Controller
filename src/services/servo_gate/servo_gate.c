#include <stdbool.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <FreeRTOS.h>
#include <queue.h>
#include <semphr.h>
#include <task.h>
#include "activity.h"
#include "configuration.h"
#include "eeprom.h"
#include "common.h"
#include "servo_gate.h"
#include "chip_servo.h"
#include "rtos_port.h"
#include "settings.h"

/*
 * The unit's whole range of pulse, as a share of the 20 ms period: 0.40 to 2.60 ms. A position, 0 to 100 % of the
 * servo's travel, is this range (ADR-020, gate 4): fixed for good as the meaning of 0 and 100 %
 */
#define PULSE_SHORTEST 0.02f
#define PULSE_LONGEST 0.13f
#define PULSE_RANGE (PULSE_LONGEST - PULSE_SHORTEST)

// A move asked of the gate's task: commands are taken in the order asked, each to its end, so a wait ends on its own
// move (the handover's audit: a write replaced a move a mode waited for, and its wait ended on the other's)
typedef enum : uint8_t {
    COMMAND_RATIO = 0,      // the gate, both shutters, to a ratio at its speeds
    COMMAND_PLACE,          // both pulses set at once where asked
    COMMAND_SHUTTER,        // one shutter alone toward a position, followed at GATE_FOLLOW_PER_S
    COMMAND_LET_GO,         // both pulses 0 wide
} command_kind_t;

typedef struct {
    command_kind_t kind;
    uint8_t shutter;
    float a;                // the ratio, a position, or shutter 0's position to place
    float b;                // shutter 1's position to place
    uint32_t seq;           // a move's number, for its wait
} command_t;

#define COMMAND_QUEUE_LENGTH 8

// No stall outlasts its move outside a job (ADR-020, gate 5; the owner: "After each move"): once a move has ended and
// this long has passed with no other, both servos are let go, unless a job holds the gate (a charge, a purge, the
// walk), which is asked again as often until it ends. Let go, a shutter stays where its gears hold it, and the next
// move ramps from the pulse it last held
#define REST_AFTER_MS 500
#define FOLLOW_SHARE_PER_TICK (GATE_FOLLOW_PER_S / 100.0f * PULSE_RANGE * (float) portTICK_PERIOD_MS / 1000.0f)

typedef struct {
    eeprom_servo_gate_config_t eeprom_servo_gate_config;
    gate_state_t gate_state;
    gate_ratio_t gate_ratio;  // 0.0 = OPEN, 1.0 = CLOSED, -1.0 = DISABLED
    // Each shutter's pulse as a share of the period: what it last held, NAN before its first pulse; and whether both
    // are let go now (their pulses 0 wide). Written by the gate's task alone
    float held[GATE_SHUTTERS];
    bool let_go;
    // RTOS control
    TaskHandle_t control_task_handler;
    QueueHandle_t control_queue;
    SemaphoreHandle_t move_done;
    volatile uint32_t asked_seq;
    volatile uint32_t done_seq;
} servo_gate_t;

static servo_gate_t servo_gate;


bool servo_gate_enabled(void) {
    return servo_gate.eeprom_servo_gate_config.servo_gate_enable;
}


gate_state_t servo_gate_state(void) {
    return servo_gate.gate_state;
}


float servo_gate_ratio(void) {
    return servo_gate.gate_ratio;
}

// Const settings
const uint16_t _pwm_full_scale_level = 65535;


const eeprom_servo_gate_config_t default_eeprom_servo_gate_config = {
    .servo_gate_config_rev = 0,
    .servo_gate_enable = false,
    .shutter0_close_duty_cycle = 0.09f,
    .shutter0_open_duty_cycle = 0.05f,
    .shutter1_close_duty_cycle = 0.05f,
    .shutter1_open_duty_cycle = 0.09f,
    .shutter_open_speed_pct_s = 5.0f,
    .shutter_close_speed_pct_s = 3.0f,
};


const char * _gate_state_string[] = {
    "Disabled",
    "Close",
    "Open"
};
const char * gate_state_to_string(gate_state_t state) {
    return _gate_state_string[state];
}

static inline float clamp01(float x) {
    if (x < 0.0f) return 0.0f;
    if (x > 1.0f) return 1.0f;
    return x;
}


static float share_of(float position) {
    float within = fminf(GATE_POSITION_MAX, fmaxf(GATE_POSITION_MIN, position));
    return PULSE_SHORTEST + within / GATE_POSITION_MAX * PULSE_RANGE;
}


static float position_of(float share) {
    return (share - PULSE_SHORTEST) / PULSE_RANGE * GATE_POSITION_MAX;
}


// A shutter's two ends, as shares of the period
static void ends_of(unsigned int shutter, float *open, float *close) {
    const eeprom_servo_gate_config_t *config = &servo_gate.eeprom_servo_gate_config;
    *open = shutter == 0 ? config->shutter0_open_duty_cycle : config->shutter1_open_duty_cycle;
    *close = shutter == 0 ? config->shutter0_close_duty_cycle : config->shutter1_close_duty_cycle;
}


// Both pulses as held now, a shutter let go or never pulsed sent 0 wide. Shutter 1's is SERVO0's pin, shutter 0's
// SERVO1's, as the slice was always written
static void send_held(void) {
    uint16_t width[GATE_SHUTTERS];
    for (unsigned int shutter = 0; shutter < GATE_SHUTTERS; shutter += 1) {
        float share = servo_gate.held[shutter];
        width[shutter] = servo_gate.let_go || isnan(share) ? 0 : (uint16_t) (_pwm_full_scale_level * share);
    }
    chip_servo_set(width[1], width[0]);
    // Said on the console as the pulses go on and off, so the rest after a move is seen (ADR-020, gate 5)
    static bool was_on = false;
    bool on = width[0] != 0 || width[1] != 0;
    if (on != was_on) {
        was_on = on;
        puts(on ? "Servo gate: pulses on" : "Servo gate: pulses off, the servos let go");
    }
}


static void hold(unsigned int shutter, float share) {
    servo_gate.held[shutter] = share;
}


// The gate at a ratio between each shutter's ends, from where each shutter is, at its speeds: the time the farthest
// shutter takes at a whole travel of its own, so both arrive together
static void move_to_ratio(float new_open_ratio) {
    float from[GATE_SHUTTERS];
    float to[GATE_SHUTTERS];
    float seconds = 0.0f;
    float was_ratio = servo_gate.gate_ratio >= 0.0f ? servo_gate.gate_ratio : 0.5f;
    float speed = new_open_ratio < was_ratio ? servo_gate.eeprom_servo_gate_config.shutter_open_speed_pct_s :
                                               servo_gate.eeprom_servo_gate_config.shutter_close_speed_pct_s;
    speed = fmaxf(speed, 0.0001f);
    bool known = true;
    for (unsigned int shutter = 0; shutter < GATE_SHUTTERS; shutter += 1) {
        float open, close;
        ends_of(shutter, &open, &close);
        to[shutter] = open + (close - open) * new_open_ratio;
        from[shutter] = servo_gate.held[shutter];
        known = known && !isnan(from[shutter]);
        float travel = fabsf(close - open);
        if (!isnan(from[shutter]) && travel > 0.0f) {
            seconds = fmaxf(seconds, fabsf(to[shutter] - from[shutter]) / travel / speed);
        }
    }
    // Let go: the pulse it last held first, so a shutter left where it was does not move (ADR-020)
    servo_gate.let_go = false;
    // Before the first pulse there is nothing to ramp from: set at once, as it always was
    uint32_t ramp_ms = known ? (uint32_t) (seconds * 1000.0f) : 0;
    if (ramp_ms > 0) {
        // A tick at a time, the task sleeping between (ADR-012; audit G1, G2). The time gone is a difference of tick
        // counts, right across their wrap
        TickType_t start_tick = xTaskGetTickCount();
        TickType_t ramp_ticks = pdMS_TO_TICKS(ramp_ms);
        while (ramp_ticks > 0) {
            TickType_t elapsed_ticks = xTaskGetTickCount() - start_tick;
            if (elapsed_ticks >= ramp_ticks) {
                break;
            }
            float share = elapsed_ticks / (float) ramp_ticks;
            for (unsigned int shutter = 0; shutter < GATE_SHUTTERS; shutter += 1) {
                hold(shutter, from[shutter] + (to[shutter] - from[shutter]) * share);
            }
            send_held();
            vTaskDelay(1);
        }
    }
    // The ends as they are now: an end set at the screen shows at once (ADR-010, gate 6)
    for (unsigned int shutter = 0; shutter < GATE_SHUTTERS; shutter += 1) {
        hold(shutter, to[shutter]);
    }
    send_held();
    if (new_open_ratio <= 0.0001f) {
        servo_gate.gate_state = GATE_OPEN;
    } else if (new_open_ratio >= 0.9999f) {
        servo_gate.gate_state = GATE_CLOSE;
    }
    servo_gate.gate_ratio = (gate_ratio_t) new_open_ratio;
}


static void finished(uint32_t seq) {
    servo_gate.done_seq = seq;
    xSemaphoreGive(servo_gate.move_done);
}


// Whether a pulse is sent now: a shutter's held, and not let go
static bool pulsing(void) {
    return !servo_gate.let_go && (!isnan(servo_gate.held[0]) || !isnan(servo_gate.held[1]));
}


static void servo_gate_control_task(void *p) {
    (void)p;
    // A shutter followed toward a position, a tick at a time; -1 when none
    int following = -1;
    float follow_to = 0.0f;
    uint32_t follow_seq = 0;
    // When the last move ended: the rest is due REST_AFTER_MS after it
    TickType_t moved_at = xTaskGetTickCount();

    while (true) {
        command_t command;
        TickType_t wait = portMAX_DELAY;
        if (following >= 0) {
            wait = 1;
        }
        else if (pulsing()) {
            TickType_t since = xTaskGetTickCount() - moved_at;
            TickType_t rest = pdMS_TO_TICKS(REST_AFTER_MS);
            wait = since >= rest ? 0 : rest - since;
        }
        bool got = xQueueReceive(servo_gate.control_queue, &command, wait) == pdTRUE;
        if (!got && following < 0) {
            // The move has had its time: let go, unless a job holds the gate, asked again after as long
            if (activity_is_job(activity_get())) {
                moved_at = xTaskGetTickCount();
            }
            else if (pulsing()) {
                servo_gate.let_go = true;
                send_held();
            }
            continue;
        }
        if (got && command.kind == COMMAND_SHUTTER) {
            // Taking the place of one under way: a slider dragged, a knob turned on
            if (following >= 0 && following != command.shutter) {
                finished(follow_seq);
            }
            following = command.shutter;
            follow_to = share_of(command.a);
            follow_seq = command.seq;
            if (isnan(servo_gate.held[following]) || servo_gate.let_go) {
                // Nothing held to follow from: the pulse it last held first, or where it is asked
                servo_gate.let_go = false;
                if (isnan(servo_gate.held[following])) {
                    hold(following, follow_to);
                }
            }
        }
        else if (got) {
            if (following >= 0) {
                finished(follow_seq);           // the next move starts from where the shutter got to
                following = -1;
            }
            switch (command.kind) {
                case COMMAND_RATIO:
                    if (command.a == GATE_RATIO_DISABLED) {
                        servo_gate.gate_state = GATE_DISABLED;
                    }
                    else {
                        move_to_ratio(clamp01(command.a));
                    }
                    break;
                case COMMAND_PLACE:
                    hold(0, share_of(command.a));
                    hold(1, share_of(command.b));
                    servo_gate.let_go = false;
                    send_held();
                    break;
                case COMMAND_LET_GO:
                default:
                    servo_gate.let_go = true;
                    send_held();
                    break;
            }
            finished(command.seq);
            moved_at = xTaskGetTickCount();
            continue;
        }
        if (following >= 0) {
            float now = servo_gate.held[following];
            float step = follow_to - now;
            if (fabsf(step) <= FOLLOW_SHARE_PER_TICK) {
                hold(following, follow_to);
                send_held();
                finished(follow_seq);
                following = -1;
                moved_at = xTaskGetTickCount();
            }
            else {
                hold(following, now + (step > 0.0f ? FOLLOW_SHARE_PER_TICK : -FOLLOW_SHARE_PER_TICK));
                send_held();
            }
        }
    }
}


// A command into the queue, its number given; 0 when the queue had no room within a tenth of a second
static uint32_t ask(command_t command) {
    rtos_critical_enter();
    command.seq = ++servo_gate.asked_seq;
    rtos_critical_exit();
    if (xQueueSend(servo_gate.control_queue, &command, pdMS_TO_TICKS(100)) != pdTRUE) {
        printf("Servo gate: a move dropped, the queue full\n");
        return 0;
    }
    return command.seq;
}


// Until the move of this number has ended: its own, never another's
static void wait_for(uint32_t seq) {
    while (seq != 0 && (int32_t) (servo_gate.done_seq - seq) < 0) {
        xSemaphoreTake(servo_gate.move_done, pdMS_TO_TICKS(10));
    }
}


void servo_gate_set_ratio(gate_ratio_t ratio, bool block_wait) {
    float r = (ratio == GATE_RATIO_DISABLED) ? GATE_RATIO_DISABLED : clamp01(ratio);
    uint32_t seq = ask((command_t) {.kind = COMMAND_RATIO, .a = r});
    if (block_wait) {
        wait_for(seq);
    }
}


static float servo_gate_shutter_at(unsigned int shutter) {
    if (shutter >= GATE_SHUTTERS || servo_gate.let_go || isnan(servo_gate.held[shutter])) {
        return NAN;
    }
    return position_of(servo_gate.held[shutter]);
}


static void servo_gate_place(float position0, float position1) {
    wait_for(ask((command_t) {.kind = COMMAND_PLACE, .a = position0, .b = position1}));
}


static void servo_gate_move_shutter(unsigned int shutter, float position) {
    if (shutter < GATE_SHUTTERS && isfinite(position)) {
        ask((command_t) {.kind = COMMAND_SHUTTER, .shutter = (uint8_t) shutter, .a = position});
    }
}


static void servo_gate_let_go(void) {
    wait_for(ask((command_t) {.kind = COMMAND_LET_GO}));
}


bool servo_gate_config_save(void) {
    bool is_ok = save_config(EEPROM_SERVO_GATE_CONFIG_BASE_ADDR, &servo_gate.eeprom_servo_gate_config, sizeof(eeprom_servo_gate_config_t));
    return is_ok;
}

/*
    The servo gate's settings, described once (ADR-003, gate 3; api_v1.md, /api/v1/settings/gate). Each end is the
    servo's position, 0 to 100 % of its travel, converted from the share of the period the record keeps (ADR-020,
    gate 4: the owner, "a conversion happens at interface layer, and do not change the EEPROM data representation")
*/
#define GATE_FIELD(member) SETTING_AT(eeprom_servo_gate_config_t, member)
#define GATE_POSITION .unit = "% of the servo's travel", .short_unit = "%", .min = 0.0f, .max = 100.0f, \
                      .edit_step = 0.5f, \
                      .shown_scale = GATE_POSITION_MAX / PULSE_RANGE, \
                      .shown_offset = -PULSE_SHORTEST * GATE_POSITION_MAX / PULSE_RANGE, .applies = "the next move"

static const setting_field_t gate_fields[] = {
    {.name = "enable", .label = "Fitted", .short_label = "Servo gate",
     .about = "The unit has a servo gate, and uses it",
     .type = SETTING_BOOLEAN, GATE_FIELD(servo_gate_enable), .applies = "now"},
    {.name = "shutter0_close_position", .label = "Shutter 0 closed", .group = "Servo position",
     .about = "Where shutter 0's servo stands when closed, from its shortest pulse (0.40 ms) to its longest (2.60 ms)",
     .type = SETTING_NUMBER, GATE_FIELD(shutter0_close_duty_cycle), GATE_POSITION},
    {.name = "shutter0_open_position", .label = "Shutter 0 open", .group = "Servo position",
     .about = "Where shutter 0's servo stands when open",
     .type = SETTING_NUMBER, GATE_FIELD(shutter0_open_duty_cycle), GATE_POSITION},
    {.name = "shutter1_close_position", .label = "Shutter 1 closed", .group = "Servo position",
     .about = "Where shutter 1's servo stands when closed",
     .type = SETTING_NUMBER, GATE_FIELD(shutter1_close_duty_cycle), GATE_POSITION},
    {.name = "shutter1_open_position", .label = "Shutter 1 open", .group = "Servo position",
     .about = "Where shutter 1's servo stands when open",
     .type = SETTING_NUMBER, GATE_FIELD(shutter1_open_duty_cycle), GATE_POSITION},
    {.name = "close_speed_per_s", .label = "Closing speed", .group = "Speed",
     .about = "How fast the gate closes: 1 is its whole travel in a second",
     .type = SETTING_NUMBER, GATE_FIELD(shutter_close_speed_pct_s), .unit = "full travels a second", .short_unit = "/s",
     .min = 0.01f, .max = 100.0f, .edit_step = 0.5f, .applies = "the next move"},
    {.name = "open_speed_per_s", .label = "Opening speed", .group = "Speed",
     .about = "How fast the gate opens",
     .type = SETTING_NUMBER, GATE_FIELD(shutter_open_speed_pct_s), .unit = "full travels a second", .short_unit = "/s",
     .min = 0.01f, .max = 100.0f, .edit_step = 0.5f, .applies = "the next move"},
};


static void *gate_settings_live(int32_t id) {
    (void) id;
    return &servo_gate.eeprom_servo_gate_config;
}


static void gate_settings_apply(const void *before, int32_t id) {
    (void) id;
    const eeprom_servo_gate_config_t *was = before;
    // Turned on or off, the gate's state is as a start leaves it: the servo is not moved
    if (servo_gate.eeprom_servo_gate_config.servo_gate_enable != was->servo_gate_enable) {
        servo_gate.gate_state = servo_gate.eeprom_servo_gate_config.servo_gate_enable ? GATE_OPEN : GATE_DISABLED;
    }
}


static bool gate_settings_is_saved(void) {
    return config_is_saved(EEPROM_SERVO_GATE_CONFIG_BASE_ADDR, &servo_gate.eeprom_servo_gate_config,
                           sizeof(servo_gate.eeprom_servo_gate_config));
}


static const settings_resource_t gate_settings = {
    .path = "/api/v1/settings/gate",
    .save_path = "/api/v1/settings/gate/save",
    .revert_path = "/api/v1/settings/gate/revert",
    .addr = EEPROM_SERVO_GATE_CONFIG_BASE_ADDR,
    .label = "Servo gate",
    .about = "The gate between the tricklers and the cup",
    SETTING_FIELDS(gate_fields),
    .refused_while = SETTINGS_REFUSED_IN_THROW,
    .size = sizeof(eeprom_servo_gate_config_t),
    .live = gate_settings_live,
    .apply = gate_settings_apply,
    .save = servo_gate_config_save,
    .is_saved = gate_settings_is_saved,
};


bool servo_gate_config_init() {
    bool is_ok = true;

    // Read charge mode config from EEPROM
    memset(&servo_gate, 0x0, sizeof(servo_gate));
    servo_gate.held[0] = NAN;
    servo_gate.held[1] = NAN;
    // Whatever is found, the struct holds settings to run on (ADR-017, gate 1)
    load_config(EEPROM_SERVO_GATE_CONFIG_BASE_ADDR, &servo_gate.eeprom_servo_gate_config,
                &default_eeprom_servo_gate_config, sizeof(eeprom_servo_gate_config_t));

    settings_register(&gate_settings);

    // Initialize settings
    if (servo_gate.eeprom_servo_gate_config.servo_gate_enable) {
        servo_gate.gate_state = GATE_OPEN;
    }
    else {
        servo_gate.gate_state = GATE_DISABLED;
    }

    return is_ok;
}


bool servo_gate_init() {
    bool is_ok = true;

    is_ok = servo_gate_config_init();

    // The two servos' pulses at 50 Hz, on one timer
    if (!chip_servo_open(SERVO0_PWM_PIN, SERVO1_PWM_PIN)) {
        printf("Servo gate: its two pins share no PWM\n");
        is_ok = false;
    }

    // Start the RTOS task and queue
    servo_gate.control_queue = xQueueCreate(COMMAND_QUEUE_LENGTH, sizeof(command_t));
    servo_gate.move_done = xSemaphoreCreateBinary();

    rtos_task_start(servo_gate_control_task, "servo_gate_controller", 1024, NULL, 8, &servo_gate.control_task_handler);

    // No, we don't set the servo gate state

    return is_ok;
}


const gate_t *servo_gate_calls(void) {
    static const gate_t calls = {
        .enabled = servo_gate_enabled,
        .state = servo_gate_state,
        .ratio = servo_gate_ratio,
        .set_ratio = servo_gate_set_ratio,
        .shutter_at = servo_gate_shutter_at,
        .place = servo_gate_place,
        .move_shutter = servo_gate_move_shutter,
        .let_go = servo_gate_let_go,
    };
    return &calls;
}
