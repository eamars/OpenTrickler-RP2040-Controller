/*
 * What the firmware does when it cannot go on, on the ESP32-S3 (fault_handler.h; ADR-007, gate 4).
 *
 * Every panic of ESP-IDF's goes through esp_panic_handler(): an exception, a failed assert, an abort, the interrupt
 * watchdog. It has no hook before its own work, so the linker wraps it (CMakeLists.txt, --wrap), as Espressif's own
 * panic test does: the stop handed over (the motors': the step pulses off, then the drivers) runs first. ESP-IDF has
 * stalled the other core by then, so nothing feeds the pulses; the stop cuts what was queued. Then ESP-IDF's handler
 * prints and restarts the chip, which stops every peripheral.
 */
#include <stddef.h>
#include <stdint.h>

#include "esp_attr.h"

#include "fault_handler.h"

#ifdef RC_TEST_FAULT
#include "esp_rom_sys.h"
#include "hal/pcnt_ll.h"

#define FAULT_TEST_UNITS 4      // the S3's PCNT units: the step pulses' counters among them

// A test build (`pulses` in its ESP32 form, ADR-007, gate 4): no probe watches the pins, so the step pulses' own
// counters, which count on in hardware through a panic, are read on either side of the stop
static void IRAM_ATTR fault_test_counts(int16_t counts[FAULT_TEST_UNITS]) {
    for (uint32_t unit = 0; unit < FAULT_TEST_UNITS; unit += 1) {
        counts[unit] = (int16_t) pcnt_ll_get_count(&PCNT, unit);
    }
}
#endif

// The stop handed over (fault_handler.h); NULL until then, when nothing of ours turns yet
static void (*fault_stop)(void) = NULL;


void fault_handler_set_stop(void (*stop)(void)) {
    fault_stop = stop;
}


void __real_esp_panic_handler(void *info);

void IRAM_ATTR __wrap_esp_panic_handler(void *info) {
#ifdef RC_TEST_FAULT
    // The steps of the 1 ms as the fault came, then of the 50 ms after the stop, on each counter
    int16_t first[FAULT_TEST_UNITS], before[FAULT_TEST_UNITS], stopped[FAULT_TEST_UNITS], after[FAULT_TEST_UNITS];
    fault_test_counts(first);
    esp_rom_delay_us(1000);
    fault_test_counts(before);
#endif
    if (fault_stop != NULL) {
        fault_stop();
    }
#ifdef RC_TEST_FAULT
    fault_test_counts(stopped);
    esp_rom_delay_us(50000);
    fault_test_counts(after);
    esp_rom_printf("\n@pulses before_1ms=%d,%d after_50ms=%d,%d stop=%d\n", (int16_t) (before[0] - first[0]),
                   (int16_t) (before[1] - first[1]), (int16_t) (after[0] - stopped[0]),
                   (int16_t) (after[1] - stopped[1]), fault_stop != NULL);
#endif
    __real_esp_panic_handler(info);
}
