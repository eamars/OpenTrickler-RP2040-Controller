#ifndef CHARGE_MODE_H_
#define CHARGE_MODE_H_

#include <stdint.h>
#include "activity.h"
#include "job_steps.h"
#include "common.h"
#include "events.h"
#include "neopixel_led.h"



#define WEIGHT_STRING_LEN 8

typedef enum {
    CHARGE_MODE_EXIT = 0,
    CHARGE_MODE_WAIT_FOR_ZERO = 1,
    CHARGE_MODE_WAIT_FOR_COMPLETE = 2,
    CHARGE_MODE_WAIT_FOR_CUP_REMOVAL = 3,
    CHARGE_MODE_WAIT_FOR_CUP_RETURN = 4,
} charge_mode_state_t;

typedef struct {
    uint16_t charge_mode_data_rev;

    float coarse_stop_threshold;
    float fine_stop_threshold;

    float set_point_sd_margin;
    float set_point_mean_margin;
    float coarse_stop_gate_ratio; // 0.0=open, 1.0=close, -1.0=disabled (optional)

    bool coarse_stop_backoff_enable;
    float coarse_stop_backoff_turns; // 0.125, 0.25, 0.5, 1.0
    float coarse_stop_backoff_speed_rps; // if <=0 uses min speed

    decimal_places_t decimal_places;

    // Precharge
    bool precharge_enable;
    uint32_t precharge_time_ms;
    float precharge_speed_rps;

    // LED related settings
    rgbw_u32_t neopixel_normal_charge_colour;
    rgbw_u32_t neopixel_under_charge_colour;
    rgbw_u32_t neopixel_over_charge_colour;
    rgbw_u32_t neopixel_not_ready_colour;

    // The calibration's cup (ADR-009 step 1, items 1 and 2), in the scale's unit; -1 never calibrated. Appended at the
    // end: an earlier version's record is kept by load_config (ADR-009, gate 2)
    float cup_capacity;
    float cup_weight;           // kept in the record, unused since the PR's review (2026-11-27)
    // The auto-tuner's switch (ADR-009 step 2, gate 3), off by default (the owner, 2026-11-27). Appended at the end: an
    // earlier version's record is kept by load_config, this field its default
    bool auto_tune;
    // The forecast's switch (ADR-009 step 2, the owner, 2026-11-27), off by default: the forecast, its speed cap and
    // the starved stop. Appended at the end, past the struct's old tail padding (auto_tune's three bytes): a record
    // stored before it is 76 bytes, found at that size, and this field takes its default
    bool forecast __attribute__((aligned(4)));
    // The wait after the gate's close before the precharge (ADR-022), in ms. Appended at the end, at 80, past the tail
    // padding: a record stored before it is 80 bytes, found at that size, and this field takes its default, 500 ms,
    // the fixed wait every version before it made
    uint32_t precharge_delay_ms;
    // The display's backlight in the status's colour through a charge (ADR-025), off by default. Appended at the end, at
    // 84, the record 88 bytes: one stored before it is 84 bytes, found at that size, and this field takes its default
    bool backlight_follows_status;
    // How far from the target a good throw may be, either way (ADR-026). Appended at the end, at 88, past the padding,
    // the record 92 bytes. Its default is -1, never set: the load then gives it the record's own fine_stop_threshold,
    // which judged a throw in every version before it (charge_mode_set_acceptance)
    float acceptance_threshold;
} eeprom_charge_mode_data_t;

typedef struct {
    eeprom_charge_mode_data_t eeprom_charge_mode_data;
    float target_charge_weight;
    uint32_t charge_mode_event;
    charge_mode_state_t charge_mode_state;
} charge_mode_config_t;


// C Functions
#ifdef __cplusplus
extern "C" {
#endif

/*
 * How the charge record is read (charge_mode_layout.c): append-only from v2.0.0's 64 bytes; below it only v1.21's 52,
 * field by field. v1.19 and v2.0.0 inserted fields in it (ADR-009's review, B1); the owner's floor is v1.21
 */
extern const config_layout_t charge_mode_layout;
// The acceptance threshold of a record that never had one: its fine stop threshold (ADR-026). True when it was given
// it, to be stored: from then on it is the person's, and no later load writes it
bool charge_mode_set_acceptance(eeprom_charge_mode_data_t *data);


bool charge_mode_config_init(void);
// Its settings' table, for the API and the console (charge_mode_settings.c; ADR-003, gate 3)
bool charge_mode_settings_register(void);

uint8_t charge_mode_menu(void);
// The charge's state in its own words ("Waiting for Zero", "Target: 30.00", a fault's reason), as the screen
// shows it (ADR-010, gate 4)
const char *charge_mode_get_title(void);
// The charge as a job (ADR-020, gate 3): one screen, no steps
extern const job_desc_t charge_job;
bool charge_mode_config_save(void);

// The seconds of the throw under way, or of the last one (ADR-003's GET /api/v1/charge; the screen's own figure)
float charge_mode_get_elapsed_s(void);

/*
 * One target for the unit: the chosen charge profile's (ADR-014; charge_profiles.h, which writes it). 0 when not set.
 * A target is one the menu's digits can show: 0.01 to 999.99 at two decimals, 0.001 to 99.999 at three, in their
 * steps. Between throws it is the next throw's.
 */
float charge_mode_get_target(void);
// The target of the throw under way, or of the last one: what the charge is throwing to. 0 before the first
float charge_mode_get_throw_target(void);
// Where the charge is in its cycle; CHARGE_MODE_EXIT when none runs
charge_mode_state_t charge_mode_get_state(void);
// The charge's stored settings, to read (the cup's capacity, the decimals, the zero's margins). They are written
// through the settings' table only
const eeprom_charge_mode_data_t *charge_mode_get_stored(void);
bool charge_mode_target_fits(float target);
// A weight as a person reads it, on the screen and the web: at the charge's decimal places, live; "no reading" for
// none (ADR-020, gate 3: the menu's and a job's steps' one way)
void charge_mode_weight_text(float weight, char *out, size_t room);
// The same at other decimals: a change of decimal places is refused for a target they cannot show (review D2)
bool charge_mode_target_fits_at(float target, decimal_places_t places);

/*
 * A charge asked from outside the menu, by the API or the console (gate 4): handed to the menu with no wait, or
 * refused. charge_profile (-1: the one chosen) is chosen, and target (NAN: its own) and powder_profile (-1: its own)
 * written into it, live, only once the start is taken, so a start refused writes nothing; the caller has checked
 * them. A stop is activity_request_stop(ACTIVITY_CHARGE, by).
 */
typedef enum {
    CHARGE_START_OK = 0,
    CHARGE_START_BUSY,          // a job runs, a start is asked already, or a person has a mode or a view at the unit
    CHARGE_START_DRIVER_FAULT,
    CHARGE_START_NO_TARGET,
    CHARGE_START_NO_SCALE,      // no make reads the scale: the stored one is not in this build (scale_reads())
    CHARGE_START_NO_STORAGE,    // the EEPROM does not answer: nothing set or tuned could be kept (ADR-017, gate 1)
} charge_start_result_t;
charge_start_result_t charge_mode_request_start(activity_by_t by, float target, int powder_profile,
                                                int charge_profile);

// What the controller costs (ADR-009, gate 3), since the unit started: its time each millisecond and each reading, the
// most and the mean, in microseconds; the heap's least free while a charge ran; the throw's own weight a turn's fits
// finished at their boundary, not on the ticks before it (ADR-018, gate 2)
typedef struct {
    uint32_t tick_most_us;
    uint32_t tick_mean_us;
    uint32_t reading_most_us;
    uint32_t reading_mean_us;
    uint32_t heap_low;
    uint32_t fit_late;
} charge_cost_t;
void charge_mode_get_cost(charge_cost_t * cost);

// The charge as GET /api/v1/charge gives it
typedef struct {
    const char *state;      // idle, starting, zeroing, charging, waiting_for_cup_removal, waiting_for_cup_return, fault
    bool in_throw;
    uint16_t throw_number;  // this throw's, or the last's: from 1 at each start of the unit
    bool paused;            // a throw waits for readings (ADR-013)
    float target;           // 0: unset
    float elapsed_s;        // the running throw's, else the last one's; NaN before its pour (ADR-024)
    uint16_t last_throw;
    event_result_t last_result;
    event_reason_t last_reason;
    float last_weight;
    bool last_simulated;    // the last throw was thrown with the simulated scale (ADR-024)
} charge_status_t;
void charge_mode_get_status(charge_status_t *status);


#ifdef __cplusplus
}  // __cplusplus
#endif


#endif  // CHARGE_MODE_H_