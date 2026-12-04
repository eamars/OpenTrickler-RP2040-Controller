#ifndef GATE_H_
#define GATE_H_
/*
 * The powder's gate, as charge mode, the cleanup, the menu and the API ask of one (ADR-006, gate 9). A build may carry
 * no gate: then none is handed over at start-up, and each call below answers as a unit with no gate (never enabled,
 * its state disabled, nothing moved). The servo gate is handed over by the start-up's wiring when the build carries
 * it (gate_set()); no module below it names the servo gate.
 *
 * Handed over once, before any task starts, and never changed.
 */
#include <stdbool.h>

// A gate's ratio: 0.0 open, 1.0 closed, any value between proportional; -1.0 disabled
typedef float gate_ratio_t;
#define GATE_RATIO_OPEN         (0.0f)
#define GATE_RATIO_CLOSED       (1.0f)
#define GATE_RATIO_DISABLED     (-1.0f)

/*
 * A shutter's servo, as the walk and the plugs' check set it (ADR-020, gate 4): its position, 0 to 100 % of its travel
 * from the shortest pulse the unit sends (0.40 ms) to the longest (2.60 ms), the unit's own range, so nothing is
 * assumed of the servo. A shutter moved alone follows what is asked at GATE_FOLLOW_PER_S at most: nothing snaps.
 */
#define GATE_POSITION_MIN       (0.0f)
#define GATE_POSITION_MAX       (100.0f)
#define GATE_FOLLOW_PER_S       (25.0f)
#define GATE_SHUTTERS           2

typedef enum {
    GATE_DISABLED = 0,
    GATE_CLOSE,
    GATE_OPEN,
} gate_state_t;

// What a gate gives: each call as the one below of the same name
typedef struct {
    bool (*enabled)(void);
    gate_state_t (*state)(void);
    gate_ratio_t (*ratio)(void);
    void (*set_ratio)(gate_ratio_t ratio, bool block_wait);
    float (*shutter_at)(unsigned int shutter);
    void (*place)(float position0, float position1);
    void (*move_shutter)(unsigned int shutter, float position);
    void (*let_go)(void);
} gate_t;

#ifdef __cplusplus
extern "C" {
#endif

void gate_set(const gate_t *gate);              // the build's gate, kept by its address
bool gate_present(void);                        // a gate was handed over: the build carries one
bool gate_enabled(void);                        // fitted and on in its settings: charge mode uses it
gate_state_t gate_state(void);
gate_ratio_t gate_ratio(void);
void gate_set_ratio(gate_ratio_t ratio, bool block_wait);
// A shutter's position now (0 to 100 %); NAN while its servo is let go, or before its first pulse
float gate_shutter_at(unsigned int shutter);
// Both shutters' pulses set at once where asked, with no ramp: the first pulse after the servos were let go
void gate_place(float position0, float position1);
// That shutter alone toward the position, at GATE_FOLLOW_PER_S at most, the other held where it is. A move asked while
// one is under way takes its place (a slider dragged); it returns at once
void gate_move_shutter(unsigned int shutter, float position);
// Both pulses 0 wide: the servos limp, held by their gears. The gate's next move first sends the pulse it last held,
// then moves from there
void gate_let_go(void);

#ifdef __cplusplus
}
#endif

#endif  // GATE_H_
