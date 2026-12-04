// 
//            -----
//        5V |10  9 | GND
//        -- | 8  7 | --
//    (DIN)  | 6  5#| (RESET)
//  (LCD_A0) | 4  3 | (LCD_CS)
// (BTN_ENC) | 2  1 | --
//            ------
//             EXP1
//            -----
//        -- |10  9 | --
//   (RESET) | 8  7 | --
//   (MOSI)  | 6  5#| (EN2)
//        -- | 4  3 | (EN1)
//  (LCD_SCK)| 2  1 | --
//            ------
//             EXP2
// 
// For Pico W
// EXP1_6 (Neopixel) <-> PIN17 (GP13)
// 
#include <stdint.h>
#include <stdio.h>
#include <FreeRTOS.h>
#include <task.h>
#include <semphr.h>
#include <timers.h>
#include <string.h>

#include "neopixel_led.h"
#include "chip_leds.h"
#include "configuration.h"
#include "eeprom.h"
#include "common.h"
#include "activity.h"
#include "settings.h"


// The two strips: the 12864's (its knob's two LEDs and its backlight), and the one on PWM3's pin
#define NEOPIXEL_STRIP_12864 0
#define NEOPIXEL_STRIP_PWM3 1

// The lights dimmed at idle (ADR-019, gate 2): looked at this often, faded out over this long, and in again over this
// long (the owner, 2026-12-03: "make the light smooth transition as well"). The brightness is a level as the eye sees
// it; the LEDs are given its square, so the fade looks even rather than holding bright and dropping at its end
#define NEOPIXEL_DIM_LOOK_MS 20u
#define NEOPIXEL_DIM_FADE_OUT_MS 3000u
#define NEOPIXEL_DIM_FADE_IN_MS 500u
#define NEOPIXEL_FULL 255u
#define NEOPIXEL_DIM_STEP(fade_ms) ((NEOPIXEL_FULL * NEOPIXEL_DIM_LOOK_MS + (fade_ms) - 1u) / (fade_ms))
#define NEOPIXEL_DIM_DEFAULT_MINUTES 5u     // the owner, 2026-12-03
// A change of colour fades over this long, by the clock, its colours mixed as the eye sees them, as the brightness is
// (ADR-023; the owner, 2026-12-04: "Approve, 300 ms")
#define NEOPIXEL_COLOUR_FADE_MS 300u

// The 12864's strip's three lights, each a colour (PWM3's chain shows LED 1's), and a colour's four channels: the
// bytes of its _raw_colour
#define NEOPIXEL_LIGHTS 3u
#define NEOPIXEL_BACKLIGHT 0u
#define NEOPIXEL_LED1 1u
#define NEOPIXEL_LED2 2u
#define NEOPIXEL_CHANNELS 4u


// Global configuration for neopixel LED instance
neopixel_led_config_t neopixel_led_config;
const eeprom_neopixel_led_metadata_t default_neopixel_led_metadata = {
    .neopixel_data_rev = 0,
    .default_led_colours = {
        .led1_colour._raw_colour = RGB_COLOUR_DULL_WHITE,
        .led2_colour._raw_colour = RGB_COLOUR_DULL_WHITE,
        .mini12864_backlight_colour._raw_colour = RGB_COLOUR_WHITE,
    },
    .pwm_out_led_chain_count = NEOPIXEL_LED_CHAIN_COUNT_2,  // 2x LED chains by default
    .pwm_out_led_is_rgbw = true,                            // Default to RGBW
    .pwm_out_led_colour_order = NEOPIXEL_COLOUR_ORDER_RGB,  // Default to RGB colour order
    .dim_after_minutes = NEOPIXEL_DIM_DEFAULT_MINUTES,
};

// The colours last asked for, those shown on their way there (ADR-023), and the brightness they are shown at (ADR-019,
// gate 2): a brightness over whatever colours are shown, so lighting again shows what they are now. A fade runs from
// the levels shown when it was asked to the levels asked. All under the mutex
static rgbw_u32_t neopixel_asked[NEOPIXEL_LIGHTS];
static rgbw_u32_t neopixel_shown[NEOPIXEL_LIGHTS];
static uint8_t neopixel_fade_from[NEOPIXEL_LIGHTS][NEOPIXEL_CHANNELS];
static uint8_t neopixel_fade_to[NEOPIXEL_LIGHTS][NEOPIXEL_CHANNELS];
static TickType_t neopixel_fade_start;
static volatile bool neopixel_fading;   // read by the timer's look before it takes the mutex too
static bool neopixel_fades;             // the timer runs; without it a change is painted at once
static uint32_t neopixel_brightness = NEOPIXEL_FULL;
// The console's hold, to watch the fade (ADR-019, gate 2), never stored: dimmed, lit, or as the unit's state says
static volatile neopixel_led_hold_t neopixel_hold = NEOPIXEL_LED_FOLLOW;

uint32_t urgbw_u32(rgbw_u32_t colour, neopixel_colour_order_t colour_order) {

    uint32_t output;

    if (colour_order == NEOPIXEL_COLOUR_ORDER_GRB) {
        output = ((uint32_t) (colour.g) << 8) |
                 ((uint32_t) (colour.r) << 16) |
                 ((uint32_t) (colour.b)) |
                 ((uint32_t) (colour.w) << 24);
    } else if (colour_order == NEOPIXEL_COLOUR_ORDER_RGB) {
        output = ((uint32_t) (colour.r) << 8) |
                 ((uint32_t) (colour.g) << 16) |
                 ((uint32_t) (colour.b)) |
                 ((uint32_t) (colour.w) << 24);
    }
    
    return output;
}
 
static inline void put_pixel(unsigned int strip, uint32_t pixel_grb) {
    chip_leds_put(strip, pixel_grb);
}


// Low level function to bypass RTOS to configure colour directly
void _neopixel_led_set_colour(uint32_t led1_colour, uint32_t led2_colour, uint32_t mini12864_backlight_colour) {
    put_pixel(NEOPIXEL_STRIP_12864, led1_colour);  // Encoder RGB1
    put_pixel(NEOPIXEL_STRIP_12864, led2_colour);  // Encoder RGB2
    put_pixel(NEOPIXEL_STRIP_12864, mini12864_backlight_colour);  // 12864 Backlight
}

void _neopixel_pwm_out_set_colour(uint32_t new_colour) {
    for (int i = 0; i < neopixel_led_config.eeprom_neopixel_led_metadata.pwm_out_led_chain_count; i++) {
        put_pixel(NEOPIXEL_STRIP_PWM3, new_colour);
    }
}


static rgbw_u32_t neopixel_dimmed(rgbw_u32_t colour) {
    uint32_t scale = neopixel_brightness * neopixel_brightness;    // of NEOPIXEL_FULL squared
    uint32_t full = NEOPIXEL_FULL * NEOPIXEL_FULL;
    rgbw_u32_t out;
    out.r = (uint8_t) (colour.r * scale / full);
    out.g = (uint8_t) (colour.g * scale / full);
    out.b = (uint8_t) (colour.b * scale / full);
    out.w = (uint8_t) (colour.w * scale / full);
    return out;
}


// A value sent to an LED as the level the eye sees, 0 to 255: the square root of it of NEOPIXEL_FULL, rounded
static uint8_t neopixel_level(uint8_t value) {
    uint32_t square = (uint32_t) value * NEOPIXEL_FULL;
    uint32_t level = 0u;
    for (uint32_t bit = 128u; bit != 0u; bit >>= 1) {
        uint32_t trial = level | bit;
        if (trial * trial <= square) {
            level = trial;
        }
    }
    if (level < NEOPIXEL_FULL && square - level * level > (level + 1u) * (level + 1u) - square) {
        level += 1u;
    }
    return (uint8_t) level;
}


// A level as the value sent to the LED: its square, of NEOPIXEL_FULL, rounded
static uint8_t neopixel_value(uint32_t level) {
    return (uint8_t) ((level * level + NEOPIXEL_FULL / 2u) / NEOPIXEL_FULL);
}


static uint8_t neopixel_channel(rgbw_u32_t colour, uint32_t channel) {
    return (uint8_t) (colour._raw_colour >> (8u * channel));
}


// The colours shown where the fade is now, by the time since it was asked; at its end the colours asked, exactly: the
// mutex held
static void neopixel_fade_step(void) {
    uint32_t elapsed_ms = (uint32_t) (xTaskGetTickCount() - neopixel_fade_start) * portTICK_PERIOD_MS;
    if (elapsed_ms >= NEOPIXEL_COLOUR_FADE_MS) {
        memcpy(neopixel_shown, neopixel_asked, sizeof(neopixel_shown));
        neopixel_fading = false;
        return;
    }
    for (uint32_t light = 0u; light < NEOPIXEL_LIGHTS; light += 1u) {
        uint32_t raw = 0u;
        for (uint32_t channel = 0u; channel < NEOPIXEL_CHANNELS; channel += 1u) {
            int32_t from = neopixel_fade_from[light][channel];
            int32_t to = neopixel_fade_to[light][channel];
            int32_t level = from + (to - from) * (int32_t) elapsed_ms / (int32_t) NEOPIXEL_COLOUR_FADE_MS;
            raw |= (uint32_t) neopixel_value((uint32_t) level) << (8u * channel);
        }
        neopixel_shown[light]._raw_colour = raw;
    }
}


// The colours shown at the brightness now, onto both strips: the mutex held
static void neopixel_paint(void) {
    rgbw_u32_t led1_colour = neopixel_dimmed(neopixel_shown[NEOPIXEL_LED1]);
    rgbw_u32_t led2_colour = neopixel_dimmed(neopixel_shown[NEOPIXEL_LED2]);
    rgbw_u32_t mini12864_backlight_colour = neopixel_dimmed(neopixel_shown[NEOPIXEL_BACKLIGHT]);

    /* Important: do not change the order of LED update operations. 
       Neopixel LEDs on the same string are updated in the order they are sent. The update order has to be: 
        1. Encoder RGB1
        2. Encoder RGB2
        3. 12864 Backlight
    */
    _neopixel_led_set_colour(
        urgbw_u32(led1_colour, NEOPIXEL_COLOUR_ORDER_GRB),
        urgbw_u32(led2_colour, NEOPIXEL_COLOUR_ORDER_GRB),
        urgbw_u32(mini12864_backlight_colour, NEOPIXEL_COLOUR_ORDER_GRB)
    );

    /* Update PWM3 output to mirror new_led1_colour */
    // Infuse white intensity
    _neopixel_pwm_out_set_colour(
        urgbw_u32(led1_colour, neopixel_led_config.eeprom_neopixel_led_metadata.pwm_out_led_colour_order)
    );
}


void neopixel_led_set_colour(rgbw_u32_t mini12864_backlight_colour, rgbw_u32_t led1_colour, rgbw_u32_t led2_colour, bool block_wait) {
    // Assign delay time
    TickType_t ticks_to_wait = 0;
    if (block_wait) {
        ticks_to_wait = portMAX_DELAY;
    }
    // Wait for the mutex
    if (xSemaphoreTake(neopixel_led_config.mutex, ticks_to_wait) != pdTRUE) {
        return;  // unable to take mutex, return immediately
    }
    rgbw_u32_t asked[NEOPIXEL_LIGHTS];
    asked[NEOPIXEL_BACKLIGHT] = mini12864_backlight_colour;
    asked[NEOPIXEL_LED1] = led1_colour;
    asked[NEOPIXEL_LED2] = led2_colour;
    if (memcmp(asked, neopixel_asked, sizeof(asked)) == 0) {
        // The same colours: painted again, as the PWM3 chain's count or order may have changed, unless a fade paints
        if (!neopixel_fading) {
            neopixel_paint();
        }
    }
    else if (neopixel_fades) {
        // A fade from the colours shown, mid-fade too, to those asked: the timer's looks paint it (ADR-023)
        memcpy(neopixel_asked, asked, sizeof(neopixel_asked));
        for (uint32_t light = 0u; light < NEOPIXEL_LIGHTS; light += 1u) {
            for (uint32_t channel = 0u; channel < NEOPIXEL_CHANNELS; channel += 1u) {
                neopixel_fade_from[light][channel] = neopixel_level(neopixel_channel(neopixel_shown[light], channel));
                neopixel_fade_to[light][channel] = neopixel_level(neopixel_channel(asked[light], channel));
            }
        }
        neopixel_fade_start = xTaskGetTickCount();
        neopixel_fading = true;
    }
    else {
        memcpy(neopixel_asked, asked, sizeof(neopixel_asked));
        memcpy(neopixel_shown, asked, sizeof(neopixel_shown));
        neopixel_paint();
    }

    // Release resource
    xSemaphoreGive(neopixel_led_config.mutex);
}


/*
    The lights, from the timer's task: at idle faded out a step at a time, in again faster when the unit is not idle
    (ADR-019, gate 2); a change of colour faded (ADR-023). A mutex held elsewhere is waited for by no one: the next look
    tries again
*/
static void neopixel_look(TimerHandle_t timer) {
    (void) timer;
    bool dim = neopixel_hold == NEOPIXEL_LED_FOLLOW ? activity_unit() == ACTIVITY_UNIT_IDLE
                                                    : neopixel_hold == NEOPIXEL_LED_DIMMED;
    uint32_t want = dim ? 0u : NEOPIXEL_FULL;
    if (want == neopixel_brightness && !neopixel_fading) {
        return;
    }
    if (xSemaphoreTake(neopixel_led_config.mutex, 0) != pdTRUE) {
        return;
    }
    if (want > neopixel_brightness) {
        uint32_t step = NEOPIXEL_DIM_STEP(NEOPIXEL_DIM_FADE_IN_MS);
        neopixel_brightness = want - neopixel_brightness > step ? neopixel_brightness + step : want;
    }
    else if (want < neopixel_brightness) {
        uint32_t step = NEOPIXEL_DIM_STEP(NEOPIXEL_DIM_FADE_OUT_MS);
        neopixel_brightness = neopixel_brightness > step ? neopixel_brightness - step : 0u;
    }
    if (neopixel_fading) {
        neopixel_fade_step();
    }
    neopixel_paint();
    xSemaphoreGive(neopixel_led_config.mutex);
}


// The setting handed to the unit's state: its attended time (ADR-019, gate 2)
static void neopixel_dim_hand_over(void) {
    activity_set_attended_ms((uint32_t) neopixel_led_config.eeprom_neopixel_led_metadata.dim_after_minutes * 60000u);
}


/*
    The LEDs' settings, described once (ADR-003, gate 3; api_v1.md, /api/v1/settings/leds)
*/
static const setting_choice_t led_colour_order_choices[] = {
    {.held = NEOPIXEL_COLOUR_ORDER_RGB, .text = "rgb", .label = "RGB"},
    {.held = NEOPIXEL_COLOUR_ORDER_GRB, .text = "grb", .label = "GRB"},
};


#define LED_FIELD(member) SETTING_AT(eeprom_neopixel_led_metadata_t, member)
#define LED_COLOUR_APPLIES "now when no mode has the LEDs; otherwise when it gives them back"

static const setting_field_t led_fields[] = {
    {.name = "backlight_colour", .label = "Backlight", .group = "Display board",
     .about = "The display's backlight",
     .type = SETTING_COLOUR, LED_FIELD(default_led_colours.mini12864_backlight_colour),
     .applies = LED_COLOUR_APPLIES},
    {.name = "led1_colour", .label = "LED 1", .group = "Display board",
     .about = "The display board's first LED, by the encoder, when no mode colours it; PWM3's LEDs follow it",
     .type = SETTING_COLOUR, LED_FIELD(default_led_colours.led1_colour), .applies = LED_COLOUR_APPLIES},
    {.name = "led2_colour", .label = "LED 2", .group = "Display board",
     .about = "The display board's second LED, when no mode colours it",
     .type = SETTING_COLOUR, LED_FIELD(default_led_colours.led2_colour), .applies = LED_COLOUR_APPLIES},
    {.name = "pwm3_chain_count", .label = "PWM3 LEDs", .group = "PWM3",
     .about = "How many LEDs are chained on the PWM3 output",
     .type = SETTING_INTEGER, LED_FIELD(pwm_out_led_chain_count), .min = 1.0f, .max = 16.0f, .applies = "now"},
    {.name = "pwm3_colour_order", .label = "PWM3 colour order", .group = "PWM3",
     .about = "The order the PWM3 LEDs take their colours in",
     .type = SETTING_CHOICE, LED_FIELD(pwm_out_led_colour_order), SETTING_CHOICES(led_colour_order_choices),
     .applies = "now"},
    {.name = "pwm3_rgbw", .label = "PWM3 RGBW", .group = "PWM3",
     .about = "The PWM3 LEDs have a white as well as red, green and blue",
     .type = SETTING_BOOLEAN, LED_FIELD(pwm_out_led_is_rgbw), .applies = "at_restart"},
    {.name = "dim_after_minutes", .label = "Dim when idle", .group = "Display board",
     .about = "Minutes with no one at the unit (no turn, press or write over the network, no job) before its lights fade "
              "out; 0 never. The first turn or press after only lights it",
     .type = SETTING_INTEGER, LED_FIELD(dim_after_minutes), .min = 0.0f, .max = 240.0f, .applies = "now"},
};


static void *led_settings_live(int32_t id) {
    (void) id;
    return &neopixel_led_config.eeprom_neopixel_led_metadata;
}


static void led_settings_apply(const void *before, int32_t id) {
    (void) before;
    (void) id;
    neopixel_dim_hand_over();
    // A mode colours the LEDs while it runs, and paints these back when it gives them up
    if (activity_get() == ACTIVITY_NONE) {
        const neopixel_led_colours_t *colours = &neopixel_led_config.eeprom_neopixel_led_metadata.default_led_colours;
        neopixel_led_set_colour(colours->mini12864_backlight_colour, colours->led1_colour, colours->led2_colour, true);
    }
}


static bool led_settings_is_saved(void) {
    return config_is_saved(EEPROM_NEOPIXEL_LED_CONFIG_BASE_ADDR, &neopixel_led_config.eeprom_neopixel_led_metadata,
                           sizeof(eeprom_neopixel_led_metadata_t));
}


static const settings_resource_t led_settings = {
    .path = "/api/v1/settings/leds",
    .save_path = "/api/v1/settings/leds/save",
    .revert_path = "/api/v1/settings/leds/revert",
    .addr = EEPROM_NEOPIXEL_LED_CONFIG_BASE_ADDR,
    .label = "Lights",
    .about = "The display's backlight and LEDs, and the LEDs on PWM3",
    SETTING_FIELDS(led_fields),
    .refused_while = SETTINGS_REFUSED_NEVER,
    .size = sizeof(eeprom_neopixel_led_metadata_t),
    .live = led_settings_live,
    .apply = led_settings_apply,
    .save = neopixel_led_config_save,
    .is_saved = led_settings_is_saved,
};


bool neopixel_led_init(void) {
    // Initialize configuration
    memset(&neopixel_led_config, 0x0, sizeof(neopixel_led_config));
    // Whatever is found, the struct holds settings to run on (ADR-017, gate 1)
    load_config(EEPROM_NEOPIXEL_LED_CONFIG_BASE_ADDR, &neopixel_led_config.eeprom_neopixel_led_metadata,
                &default_neopixel_led_metadata, sizeof(eeprom_neopixel_led_metadata_t));

    // Initialize the mutex
    neopixel_led_config.mutex = xSemaphoreCreateMutex();
    if (neopixel_led_config.mutex == NULL) {
        printf("Unable to create neopixel LED mutex\n");
        return false;
    }

    // Configure Neopixel for mini12864 display
    if (!chip_leds_open(NEOPIXEL_STRIP_12864, NEOPIXEL_PIN, false)) {
        printf("Unable to initialize mini12864 Neopixel PIO\n");
        return false;
    }

    // Set default colour
    const neopixel_led_colours_t *colours = &neopixel_led_config.eeprom_neopixel_led_metadata.default_led_colours;
    neopixel_asked[NEOPIXEL_BACKLIGHT] = colours->mini12864_backlight_colour;
    neopixel_asked[NEOPIXEL_LED1] = colours->led1_colour;
    neopixel_asked[NEOPIXEL_LED2] = colours->led2_colour;
    memcpy(neopixel_shown, neopixel_asked, sizeof(neopixel_shown));
    _neopixel_led_set_colour(
        urgbw_u32(neopixel_led_config.eeprom_neopixel_led_metadata.default_led_colours.led1_colour, NEOPIXEL_COLOUR_ORDER_GRB),
        urgbw_u32(neopixel_led_config.eeprom_neopixel_led_metadata.default_led_colours.led2_colour, NEOPIXEL_COLOUR_ORDER_GRB),
        urgbw_u32(neopixel_led_config.eeprom_neopixel_led_metadata.default_led_colours.mini12864_backlight_colour, NEOPIXEL_COLOUR_ORDER_GRB)
    );

    // Configure Neopixel for PWM3
    if (!chip_leds_open(NEOPIXEL_STRIP_PWM3, NEOPIXEL_PWM3_PIN,
                        neopixel_led_config.eeprom_neopixel_led_metadata.pwm_out_led_is_rgbw)) {
        printf("Unable to initialize PWM3 Neopixel PIO");
        return false;
    }
    

    // Set default colour for PWM3
    // Infuse white intensity
    rgbw_u32_t colour = neopixel_led_config.eeprom_neopixel_led_metadata.default_led_colours.led1_colour;
    _neopixel_pwm_out_set_colour(
        urgbw_u32(colour, neopixel_led_config.eeprom_neopixel_led_metadata.pwm_out_led_colour_order)
    );

    settings_register(&led_settings);

    // Dimmed at idle (ADR-019, gate 2) and their colours faded (ADR-023): the attended time handed over, and the lights
    // looked at from the timer's task
    neopixel_dim_hand_over();
    TimerHandle_t look = xTimerCreate("LEDs", pdMS_TO_TICKS(NEOPIXEL_DIM_LOOK_MS), pdTRUE, NULL, neopixel_look);
    if (look == NULL || xTimerStart(look, 0) != pdPASS) {
        printf("LEDs: no timer to dim them at idle or fade their colours; they stay lit and change at once\n");
    }
    else {
        neopixel_fades = true;
    }

    return true;
}


void neopixel_led_hold(neopixel_led_hold_t hold) {
    neopixel_hold = hold;
}


const neopixel_led_colours_t *neopixel_led_default_colours(void) {
    return &neopixel_led_config.eeprom_neopixel_led_metadata.default_led_colours;
}


bool neopixel_led_config_save() {
    bool is_ok = save_config(EEPROM_NEOPIXEL_LED_CONFIG_BASE_ADDR, &neopixel_led_config.eeprom_neopixel_led_metadata, sizeof(eeprom_neopixel_led_metadata_t));
    return is_ok;
}


