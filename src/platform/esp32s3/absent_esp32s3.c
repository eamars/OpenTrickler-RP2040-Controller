/*
 * The platform's interfaces this chip does not give yet (ADR-007, gate 2): each answers as a part that is not there,
 * as the firmware already handles one (no EEPROM, no radio, no driver, no step pulses), so its own fail-early paths
 * run. Each says so once, with the gate that brings it. A part moves out of this file into its own as its gate builds
 * it: the pins, the I2C, the SPI and the LED strips went in gate 3; the serial ports, the step pulses, the fault's
 * stop and the servos in gate 4; the network and the board's LED in gate 5; the image slots in gate 6.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "update_slots.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


typedef enum {
    ABSENT_SLOTS = 0,
    ABSENT_COUNT,
} absent_part_t;

static const struct {
    const char *name;
    int gate;
} absent_parts[ABSENT_COUNT] = {
    [ABSENT_SLOTS] = {"the image slots", 6},
};

static bool absent_said[ABSENT_COUNT];

// Said once, the first time the part is asked for
static void absent_say(absent_part_t part) {
    if (!absent_said[part]) {
        absent_said[part] = true;
        printf("ESP32-S3: %s not here yet (ADR-007, gate %d)\n", absent_parts[part].name, absent_parts[part].gate);
    }
}


// --- The image slots (update_slots.h): the chip cannot tell, so no update is taken

bool update_slots_read(update_slots_t *slots) {
    memset(slots, 0, sizeof(*slots));
    slots->running = -1;
    absent_say(ABSENT_SLOTS);
    return false;
}

uint32_t update_slots_running_version(void) {
    return 0;
}

void update_slots_read_first(const uint8_t *first, uint32_t bytes, update_slots_image_t *image) {
    (void) first;
    (void) bytes;
    memset(image, 0, sizeof(*image));
}

bool update_slots_read_free(const update_slots_t *slots, update_slots_image_t *image) {
    (void) slots;
    memset(image, 0, sizeof(*image));
    return false;
}

bool update_slots_free_hash_holds(const update_slots_t *slots) {
    (void) slots;
    return false;
}

bool update_slots_write(const update_slots_t *slots, uint32_t at, const uint8_t *piece) {
    (void) slots;
    (void) at;
    (void) piece;
    return false;
}

int update_slots_try_other(void) {
    return -1;
}

int update_slots_confirm(void) {
    return -1;
}

void update_slots_trial_watchdog(bool on) {
    (void) on;
}

void update_slots_trial_feed(void) {
}

void update_slots_note_write(uint32_t first, uint32_t second) {
    (void) first;
    (void) second;
}

void update_slots_note_read(uint32_t *first, uint32_t *second) {
    *first = 0;
    *second = 0;
}
