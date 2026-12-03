#ifndef SCALE_H_
#define SCALE_H_

#include <FreeRTOS.h>
#include <stdint.h>

#include <semphr.h>



// A make of scale: how its frames are found and read (drivers/scale_protocols)
#include "scale_make.h"


// The simulated scale (simulated_scale.c): its task, and its zero
typedef struct {
    void (*read_loop_task)(void *self);
    void (*force_zero)(void);
} scale_handle_t;


typedef enum : uint8_t {
    BAUDRATE_4800 = 0,
    BAUDRATE_9600 = 1,
    BAUDRATE_19200 = 2,
} scale_baudrate_t;


typedef enum : uint8_t {
    UART_FMT_8D_1S_NP = 0,
    UART_FMT_7D_1S_NP = 1,
} scale_uart_format_t;


typedef enum : uint8_t {
    SCALE_DRIVER_AND_FXI = 0,
    SCALE_DRIVER_STEINBERG_SBS = 1,
    SCALE_DRIVER_GNG_JJB = 2,
    SCALE_DRIVER_USSOLID_JFDBS = 3,
    SCALE_DRIVER_JM_SCIENCE = 4,
    SCALE_DRIVER_CREEDMOOR = 5,
    SCALE_DRIVER_RADWAG_PS_R2 = 6,
    SCALE_DRIVER_SARTORIUS = 7,
    SCALE_DRIVER_GENERIC_DRV = 8,
    SCALE_DRIVER_FA_EN = 9,
    // The remote control's stand-in and a choice for a bench with no scale. Never 9, which v1.21 released as the
    // FA-E/EN; a stored driver's value is never renumbered or reused (AGENTS.md). Far from the real makes' run
    // (0 to 9, and the next ones), so a make a maintenance release adds cannot meet it.
    SCALE_DRIVER_SIMULATED = 100,
} scale_driver_t;


typedef enum {
    SCALE_ACTION_NO_ACTION = 0,
    SCALE_ACTION_FORCE_ZERO = 1,
} scale_action_t;


// The scale's lag is kept at this many flows (ADR-009 step 1, item 4)
#define SCALE_LAG_POINTS 5

typedef struct {
    float flow_per_s;           // the weight a second it was measured at; -1 never calibrated
    float lag_ms;               // how far the reading ran behind the powder poured at that flow
} scale_lag_point_t;

typedef struct {
    uint16_t scale_data_rev;
    scale_driver_t scale_driver;
    scale_baudrate_t scale_baudrate;
    scale_uart_format_t scale_uart_format;
    // The calibration's scale (ADR-009 step 1, items 3 and 4); -1 never calibrated. Appended at the end: an earlier
    // version's record is kept by load_config (ADR-009, gate 2)
    float settle_ms;
    scale_lag_point_t lag[SCALE_LAG_POINTS];    // slowest flow first
} eeprom_scale_data_t;


typedef struct {
    eeprom_scale_data_t persistent_config;
    SemaphoreHandle_t scale_measurement_ready;
    SemaphoreHandle_t scale_serial_write_access_mutex;
    float current_scale_measurement;
} scale_config_t;


#ifdef __cplusplus
extern "C" {
#endif

// Scale related calls
bool scale_init();

float scale_get_current_measurement();

/**
 * @brief The one way a reading is published (ADR-013). The port's reader and the simulated scale call it, in place
 * of writing the measurement themselves. A frame with no number is given as NaN, for every make (ADR-017, gate 2). A value that is not a
 * finite number, NaN or an infinity, is not published: the reading is not changed, the charge is not told of a new
 * one, and it is counted (scale_get_bad_frames()). So a bad frame is a frame that never came.
 */
void scale_publish_measurement(float weight);
uint32_t scale_get_bad_frames(void);

/**
 * @brief The scale's usual time between readings, in ms: the median of its last 16 published readings' intervals,
 * so each scale's own rhythm (ADR-013). 0 until SCALE_RHYTHM_MIN_INTERVALS are known; a charge waits for ten steady
 * readings before it pours, so by then it is known.
 */
#define SCALE_RHYTHM_MIN_INTERVALS 4
uint32_t scale_get_usual_interval_ms(void);

/**
 * @brief The remote control's simulated scale (ADR-001): main's simulated driver stands in for the stored one
 * until scale_simulation_stop() or a restart. Nothing is stored.
 * @return false when the stored driver is already the simulated one, or its task could not start.
 */
bool scale_simulation_start(void);
void scale_simulation_stop(void);
bool scale_simulation_is_on(void);
bool scale_block_wait_for_next_measurement(uint32_t block_time_ms, float * current_measurement);
// The next reading if one has come since the last taken, else false at once (ADR-009, gate 3: the charge's millisecond)
bool scale_take_new_measurement(float * current_measurement);

/**
 * @brief The remote control's frame tap (ADR-013): while it is on, each frame the reader finds, of every make
 * (ADR-017, gate 2), is copied to the console as it came, with the value it read as. Nothing is stored.
 */
void scale_tap_set(bool on);
bool scale_tap_is_on(void);

/**
 * @brief The remote control's switch of the reader's asks (ADR-019, gate 1): off, a make that is asked for its readings
 * (the G&G) is asked nothing until it is on again. On from the start; never stored.
 */
void scale_set_asking(bool on);
bool scale_is_asking(void);
// Whether an asked make is asked now (ADR-019): switched on, and its weight wanted
bool scale_asks_now(void);

/**
 * @brief The weight read by a person or their agent (ADR-019, gate 1): wanted for a while after, so a scale that is
 * asked for its readings (the G&G) is asked again. scale_want_weight() only marks it (the screen: its next draw shows
 * the reading); scale_read_weight() also waits for a reading asked since, at most within_ms (the API, the console),
 * and gives NAN when none came. A read that only follows the weight (the event stream, the charge's status) calls
 * neither: a page left open does not keep the scale asked.
 */
void scale_want_weight(void);
float scale_read_weight(uint32_t within_ms);

/**
 * @brief Faults the remote control puts into the simulated scale (ADR-013); nothing is stored.
 * simulated_scale_set_rate(): readings a second, 1 to 50 (100 ms between readings until set); false if out of range.
 * simulated_scale_send_bad(): its next reading is a frame that did not parse, published as the drivers do.
 * simulated_scale_go_quiet(): nothing published for that many ms; its powder keeps falling meanwhile.
 */
bool simulated_scale_set_rate(float per_second);
float simulated_scale_get_rate(void);
void simulated_scale_send_bad(void);
// A weight published in place of the simulated powder's, until it is switched off (ADR-012); never stored
void simulated_scale_force_weight(bool forced, float weight);
void simulated_scale_go_quiet(uint32_t ms);
// sim lag (ADR-016, gate 2): the powder shows this many ms after it is poured, 0 to 2000, never snapped to the
// target, so a throw can land over; 0, the default, as before. False if out of range or no room for it
bool simulated_scale_set_lag(uint32_t ms);
uint32_t simulated_scale_get_lag(void);

/**
 * @brief Print one frame as "@sf <ms> <value> <bytes>" when the tap is on: the time since boot in ms, the value
 * the driver made of it, and the frame's bytes in hex. Does nothing when the tap is off.
 */
void scale_tap_frame(const uint8_t * bytes, size_t len, float value);

void set_scale_driver(scale_driver_t scale_driver);
// The driver that runs: the stored one, or the simulated scale while the remote control has it on (ADR-003, gate 3)
scale_driver_t scale_get_running_driver(void);
// A make reads the scale (or the simulated scale does): false when the stored make is not in this build
bool scale_reads(void);

// The name of the driver that runs
const char * get_scale_driver_string();

// Whether the driver that runs can ask its scale to zero
bool scale_can_zero(void);
// Ask the scale to zero, counted: a charge waiting for zero takes no readings from before one (gate 4)
void scale_ask_zero(void);
uint32_t scale_get_zero_count(void);
// A driver's name in the API ("and_fxi")
const char *scale_driver_api_name(scale_driver_t driver);

bool scale_config_save(void);

// The start-up's wiring, before scale_init(): a make the build carries, by its stored number. The scale names no
// make but its own simulated one (ADR-006, gate 6); the port's one reader reads the stored one's frames (ADR-017,
// gate 2). False when there is no room for it
bool scale_register_make(scale_driver_t driver, const scale_make_t *make);

// The scale's stored settings, to read: its make and serial format, and what the calibration measured of it
// (ADR-009 step 1). They are written through the settings' table only
const eeprom_scale_data_t *scale_get_stored(void);

// The simulated scale snaps to a target as a charge nears it. Who knows the target hands the simulation where to
// read it (the start-up's wiring: the charge's throw); with none handed over there is no target (ADR-006, gate 6)
void scale_simulation_set_target_source(float (*target)(void));

// Low lever handler for writing data to the scale
void scale_write(const char * command, size_t len);

// REST


// Features


#ifdef __cplusplus
}
#endif


#endif