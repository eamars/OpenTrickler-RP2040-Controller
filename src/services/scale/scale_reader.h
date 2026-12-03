#ifndef SCALE_READER_H_
#define SCALE_READER_H_

#include "scale_make.h"

/*
    The scale's one reader (ADR-017, gate 2): a task on the scale's serial port that waits for each byte, finds the
    running make's frames and publishes what they read. Its argument is the make (const scale_make_t *).
*/
void scale_reader_task(void *make);

// The port was drained while the reader stood (the simulated scale's hand-over): its next frame is found afresh
void scale_reader_restart(void);

// Whether the reader asks a make that is asked for its readings (ADR-019, gate 1): on from the start; never stored
void scale_reader_set_asking(bool on);
bool scale_reader_is_asking(void);

#endif  // SCALE_READER_H_
