#ifndef SERVO_GATE_H_
#define SERVO_GATE_H_
/*
 * The servo gate: two shutters, each on a servo of its own, between the tricklers and the cup. The rest of the
 * firmware asks it as the gate (gate.h), handed over by the start-up's wiring; no module below it names it.
 *
 * Its record in the EEPROM: each shutter's two ends as a share of the 20 ms period at 50 Hz, and the two speeds. A
 * person and a client see each end as the servo's position, 0 to 100 % (ADR-020, gate 4): the settings' table converts
 * it, and the record is as it was.
 */
#include <stdbool.h>
#include <stdint.h>

#include "gate.h"       // its ratio and states: the gate's, which the rest of the firmware asks (ADR-006, gate 9)

typedef struct {
    uint16_t servo_gate_config_rev;
    bool servo_gate_enable;
    float shutter0_close_duty_cycle;
    float shutter0_open_duty_cycle;
    float shutter1_close_duty_cycle;
    float shutter1_open_duty_cycle;
    float shutter_close_speed_pct_s;  // Per shutter speed (full travels a second)
    float shutter_open_speed_pct_s;  // Per shutter speed (full travels a second)
} eeprom_servo_gate_config_t;

#ifdef __cplusplus
extern "C" {
#endif

bool servo_gate_init(void);
bool servo_gate_config_save(void);
const char * gate_state_to_string(gate_state_t);
bool servo_gate_enabled(void);          // fitted and on in its settings: charge mode uses it
gate_state_t servo_gate_state(void);
float servo_gate_ratio(void);
void servo_gate_set_ratio(float ratio, bool block_wait);
// The servo gate as the gate the rest of the firmware asks (gate.h): handed over by the start-up's wiring
const gate_t *servo_gate_calls(void);

#ifdef __cplusplus
}
#endif


#endif  // SERVO_GATE_H_
