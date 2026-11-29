/*
 * The platform's interfaces this chip does not give yet (ADR-007, gate 2): each answers as a part that is not there,
 * as the firmware already handles one (no EEPROM, no radio, no driver, no step pulses), so its own fail-early paths
 * run. Each says so once, with the gate that brings it. A part moves out of this file into its own as its gate builds
 * it: the pins, the I2C, the SPI and the LED strips went in gate 3; the serial ports, the step pulses, the fault's
 * stop and the servos in gate 4; the network, the board's LED with it, in gate 5; the image slots in gate 6.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "chip_net.h"
#include "update_slots.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


typedef enum {
    ABSENT_NET = 0,
    ABSENT_SLOTS,
    ABSENT_COUNT,
} absent_part_t;

static const struct {
    const char *name;
    int gate;
} absent_parts[ABSENT_COUNT] = {
    [ABSENT_NET] = {"the network", 5},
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


// --- The network (chip_net.h): the radio does not start, so the unit runs without the network ("No radio")

bool chip_net_start(void) {
    absent_say(ABSENT_NET);
    return false;
}

void chip_net_station_up(const char *host_name) {
    (void) host_name;
}

chip_net_join_t chip_net_join(const char *ssid, const char *key, chip_net_security_t security, const uint8_t *bssid,
                              uint32_t timeout_ms) {
    (void) ssid;
    (void) key;
    (void) security;
    (void) bssid;
    (void) timeout_ms;
    return CHIP_NET_JOIN_FAILED;
}

bool chip_net_leave(void) {
    return false;
}

bool chip_net_joined(void) {
    return false;
}

bool chip_net_station_address(char *buf, size_t len) {
    (void) buf;
    (void) len;
    return false;
}

bool chip_net_hotspot_address(char *buf, size_t len) {
    (void) buf;
    (void) len;
    return false;
}

bool chip_net_rssi(int32_t *rssi) {
    (void) rssi;
    return false;
}

bool chip_net_scan_start(chip_net_heard_fn heard) {
    (void) heard;
    return false;
}

bool chip_net_scanning(void) {
    return false;
}

bool chip_net_hotspot_start(const char *name, const char *key, uint8_t channel, const char *address) {
    (void) name;
    (void) key;
    (void) channel;
    (void) address;
    return false;
}

void chip_net_hotspot_stop(void) {
}

uint32_t chip_net_hotspot_addresses_given(void) {
    return 0;
}

void chip_net_announce(const char *host_name, const chip_net_service_t *services, size_t service_count,
                       const char *const *txt, size_t txt_count) {
    (void) host_name;
    (void) services;
    (void) service_count;
    (void) txt;
    (void) txt_count;
}

void chip_net_led(bool on) {
    (void) on;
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
