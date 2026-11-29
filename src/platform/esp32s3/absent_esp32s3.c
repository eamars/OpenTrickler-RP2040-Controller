/*
 * The platform's interfaces this chip does not give yet (ADR-007, gate 2): each answers as a part that is not there,
 * as the firmware already handles one (no EEPROM, no radio, no driver, no step pulses), so its own fail-early paths
 * run. Each says so once, with the gate that brings it. A part moves out of this file into its own as its gate builds
 * it: the pins, the I2C, the SPI and the LED strips (gate 3); the serial ports, the step pulses, the servos and the
 * fault's stop (gate 4); the network (gate 5); the image slots (gate 6).
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "chip_gpio.h"
#include "chip_i2c.h"
#include "chip_leds.h"
#include "chip_net.h"
#include "chip_serial.h"
#include "chip_servo.h"
#include "chip_spi.h"
#include "fault_handler.h"
#include "step_pulses.h"
#include "update_slots.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


typedef enum {
    ABSENT_GPIO = 0,
    ABSENT_I2C,
    ABSENT_SPI,
    ABSENT_LEDS,
    ABSENT_SERIAL,
    ABSENT_STEP_PULSES,
    ABSENT_SERVO,
    ABSENT_FAULT_STOP,
    ABSENT_NET,
    ABSENT_SLOTS,
    ABSENT_COUNT,
} absent_part_t;

static const struct {
    const char *name;
    int gate;
} absent_parts[ABSENT_COUNT] = {
    [ABSENT_GPIO] = {"the pins", 3},
    [ABSENT_I2C] = {"the I2C", 3},
    [ABSENT_SPI] = {"the SPI", 3},
    [ABSENT_LEDS] = {"the LED strips", 3},
    [ABSENT_SERIAL] = {"the serial ports", 4},
    [ABSENT_STEP_PULSES] = {"the step pulses", 4},
    [ABSENT_SERVO] = {"the servos", 4},
    [ABSENT_FAULT_STOP] = {"the fault's stop", 4},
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


// --- The pins (chip_gpio.h): nothing driven, every input low, no edge watched

void chip_gpio_output(unsigned int pin, bool level) {
    (void) pin;
    (void) level;
    absent_say(ABSENT_GPIO);
}

void chip_gpio_put(unsigned int pin, bool level) {
    (void) pin;
    (void) level;
}

void chip_gpio_input(unsigned int pin, bool pull_up) {
    (void) pin;
    (void) pull_up;
    absent_say(ABSENT_GPIO);
}

bool chip_gpio_get(unsigned int pin) {
    (void) pin;
    return false;
}

bool chip_gpio_on_edges(unsigned int pin, unsigned int edges, chip_gpio_edge_fn on_edge) {
    (void) pin;
    (void) edges;
    (void) on_edge;
    absent_say(ABSENT_GPIO);
    return false;
}


// --- The I2C (chip_i2c.h): no device answers, so the EEPROM reads as not reachable

void chip_i2c_open(unsigned int bus, unsigned int sda_pin, unsigned int scl_pin, uint32_t rate_hz, bool pull_ups) {
    (void) bus;
    (void) sda_pin;
    (void) scl_pin;
    (void) rate_hz;
    (void) pull_ups;
    absent_say(ABSENT_I2C);
}

bool chip_i2c_write(unsigned int bus, uint8_t addr, const uint8_t *data, size_t len) {
    (void) bus;
    (void) addr;
    (void) data;
    (void) len;
    return false;
}

bool chip_i2c_write_read(unsigned int bus, uint8_t addr, const uint8_t *out, size_t out_len, uint8_t *in,
                         size_t in_len) {
    (void) bus;
    (void) addr;
    (void) out;
    (void) out_len;
    (void) in;
    (void) in_len;
    return false;
}


// --- The SPI (chip_spi.h): the display is sent nothing

void chip_spi_open(unsigned int bus, unsigned int sck_pin, unsigned int tx_pin, uint32_t rate_hz) {
    (void) bus;
    (void) sck_pin;
    (void) tx_pin;
    (void) rate_hz;
    absent_say(ABSENT_SPI);
}

void chip_spi_write(unsigned int bus, const uint8_t *data, size_t len) {
    (void) bus;
    (void) data;
    (void) len;
}


// --- The LED strips (chip_leds.h)

bool chip_leds_open(unsigned int strip, unsigned int pin, bool rgbw) {
    (void) strip;
    (void) pin;
    (void) rgbw;
    absent_say(ABSENT_LEDS);
    return false;
}

void chip_leds_put(unsigned int strip, uint32_t bits) {
    (void) strip;
    (void) bits;
}


// --- The serial ports (chip_serial.h): nothing comes. A read given a time waits it out, as a quiet port does, so a
// reader's loop sleeps as it would

void chip_serial_open(unsigned int port, unsigned int tx_pin, unsigned int rx_pin, uint32_t baud) {
    (void) port;
    (void) tx_pin;
    (void) rx_pin;
    (void) baud;
    absent_say(ABSENT_SERIAL);
}

void chip_serial_format(unsigned int port, unsigned int data_bits, unsigned int stop_bits, chip_serial_parity_t parity) {
    (void) port;
    (void) data_bits;
    (void) stop_bits;
    (void) parity;
}

void chip_serial_baud(unsigned int port, uint32_t baud) {
    (void) port;
    (void) baud;
}

int chip_serial_read(unsigned int port) {
    (void) port;
    return CHIP_SERIAL_NONE;
}

int chip_serial_read_within(unsigned int port, uint32_t timeout_us) {
    (void) port;
    TickType_t ticks = (TickType_t) (timeout_us / 1000 * configTICK_RATE_HZ / 1000);
    if (ticks > 0 && xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
        vTaskDelay(ticks);
    }
    return CHIP_SERIAL_NONE;
}

void chip_serial_write(unsigned int port, const uint8_t *data, size_t len) {
    (void) port;
    (void) data;
    (void) len;
}


// --- The step pulses (step_pulses.h): none can be claimed, so the motors refuse to start

bool step_pulses_init(unsigned int channel, unsigned int step_pin) {
    (void) channel;
    (void) step_pin;
    absent_say(ABSENT_STEP_PULSES);
    return false;
}

void step_pulses_set_rate(unsigned int channel, float steps_per_s) {
    (void) channel;
    (void) steps_per_s;
}

float step_pulses_get_rate(unsigned int channel) {
    (void) channel;
    return 0.0f;
}

void step_pulses_feed(void) {
}

void step_pulses_get_stats(unsigned int channel, step_pulses_stats_t *stats) {
    (void) channel;
    memset(stats, 0, sizeof(*stats));
}

void step_pulses_fault_stop(void) {
}


// --- The servos (chip_servo.h)

bool chip_servo_open(unsigned int pin0, unsigned int pin1) {
    (void) pin0;
    (void) pin1;
    absent_say(ABSENT_SERVO);
    return false;
}

void chip_servo_set(uint16_t width0, uint16_t width1) {
    (void) width0;
    (void) width1;
}


// --- The fault's stop (fault_handler.h): kept for gate 4, which hooks it to ESP-IDF's panic

static void (*fault_stop)(void);

void fault_handler_set_stop(void (*stop)(void)) {
    fault_stop = stop;
    absent_say(ABSENT_FAULT_STOP);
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

// ESP-IDF's lwIP takes its memory from the system heap and keeps no counts of its heap or pools (LWIP_STATS gives
// neither): gate 5 says what the S3's `net` shows instead
bool chip_net_pool(chip_net_pool_id_t pool, chip_net_pool_t *counts) {
    (void) pool;
    memset(counts, 0, sizeof(*counts));
    return false;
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
