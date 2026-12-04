#ifndef NEOPIXEL_LED_H_
#define NEOPIXEL_LED_H_

#include <stdbool.h>
#include <stdint.h>
#include <semphr.h>
#include "common.h"



// A struct that uses 8bit bitfields to map R, G, B, W into a uint32_t memory space.
#define RGB_COLOUR_GREEN 0x00FF00ul
#define RGB_COLOUR_YELLOW 0xFFFF00ul
#define RGB_COLOUR_RED 0xFF0000ul
#define RGB_COLOUR_BLUE 0x0000FFul
#define RGB_COLOUR_WHITE 0xFFFFFFul
#define RGB_COLOUR_DULL_WHITE 0x0F0F0Ful


typedef union {
    uint32_t _raw_colour;
    struct __attribute__((__packed__)){
        // Byte order to match with hex string from the web portal
        uint8_t b;  // Blue
        uint8_t g;  // Green
        uint8_t r;  // Red
        uint8_t w;  // White
    };
} rgbw_u32_t;


typedef struct {
    rgbw_u32_t led1_colour;
    rgbw_u32_t led2_colour;
    rgbw_u32_t mini12864_backlight_colour;
} neopixel_led_colours_t;

typedef enum : uint8_t {
    NEOPIXEL_LED_CHAIN_COUNT_1 = 1,  // 1 LED from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_2 = 2,  // 2 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_3 = 3,  // 3 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_4 = 4,  // 4 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_5 = 5,  // 5 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_6 = 6,  // 6 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_7 = 7,  // 7 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_8 = 8,  // 8 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_9 = 9,  // 9 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_10 = 10, // 10 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_11 = 11, // 11 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_12 = 12, // 12 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_13 = 13, // 13 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_14 = 14, // 14 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_15 = 15, // 15 LEDs from the same chain
    NEOPIXEL_LED_CHAIN_COUNT_16 = 16, // 16 LEDs from the same chain
} neopixel_led_chain_count_t;

typedef enum : uint8_t {
    NEOPIXEL_COLOUR_ORDER_RGB = 0,  // RGB
    NEOPIXEL_COLOUR_ORDER_GRB = 1, // GRB
} neopixel_colour_order_t;


typedef struct {
    uint16_t neopixel_data_rev;
    neopixel_led_colours_t default_led_colours;

    // PWM OUT LED configurations
    neopixel_led_chain_count_t pwm_out_led_chain_count;
    neopixel_colour_order_t pwm_out_led_colour_order;
    bool pwm_out_led_is_rgbw;   // true: RGBW, false: RGB
#if RC_TEST_LAYOUT_CHANGE
    uint32_t rc_test_layout_change;     // a test build's: the stored layout another size (ADR-008, gate 2)
#endif
    // Minutes with no one at the unit before its lights fade out, 0 never (ADR-019, gate 2): the unit's attended time.
    // Appended at the end, past the struct's old tail padding (three bytes): a record stored before it is 20 bytes,
    // found at that size, and this field takes its default. After a test build's field, whose
    // build is never a user's
    uint8_t dim_after_minutes __attribute__((aligned(4)));
} eeprom_neopixel_led_metadata_t;


/* Configuration file for neopixel LEDs on both mini12864 display (including three LEDs in chain) and one dedicated LED on PWM3
   PWM3 output will mirror the LED1 colour from mini12864 display.
*/
typedef struct {
    eeprom_neopixel_led_metadata_t eeprom_neopixel_led_metadata;

    SemaphoreHandle_t mutex;
    TaskHandle_t neopixel_control_task_handler;
} neopixel_led_config_t;


#ifdef __cplusplus
extern "C" {
#endif


bool neopixel_led_init(void);
bool neopixel_led_config_save();
// The stored colours the LEDs show when nothing else is said, to read
const neopixel_led_colours_t *neopixel_led_default_colours(void);
// The colours the LEDs fade to, from those shown, over 300 ms (ADR-023); painted at once when the module has no timer
void neopixel_led_set_colour(rgbw_u32_t mini12864_backlight_colour, rgbw_u32_t led1_colour, rgbw_u32_t led2_colour, bool block_wait);

// The lights held dimmed or lit by the console, to watch the fade (ADR-019, gate 2), or following the unit's state
typedef enum {
    NEOPIXEL_LED_FOLLOW = 0,
    NEOPIXEL_LED_DIMMED,
    NEOPIXEL_LED_LIT,
} neopixel_led_hold_t;
void neopixel_led_hold(neopixel_led_hold_t hold);


// Low level function to bypass RTOS to configure colour directly
void _neopixel_led_set_colour(uint32_t led1_colour, uint32_t led2_colour, uint32_t mini12864_backlight_colour);

#ifdef __cplusplus
}
#endif

#endif  // NEOPIXEL_LED_H_