# ADR-023: progress

## The gate: built 2026-12-04, on `adr023_gate1`; not yet run on a unit

**What was built** (`src/services/leds/neopixel_led.c`, the module alone):
- The colours asked for (`neopixel_asked`) and those shown (`neopixel_shown`), three lights each. `neopixel_led_set_colour()` records a change and the tick it was asked at, with each channel's level as the eye sees it at the start (from the colours shown, mid-fade too) and at the end; it paints nothing itself. The same colours asked again are painted again as before (a change of the PWM3 chain's count or order shows at once), unless a fade is running.
- The dimming's timer (renamed "LEDs", its callback `neopixel_look`) also runs while a fade does: each look places the colours by the time since the change (300 ms, `NEOPIXEL_COLOUR_FADE_MS`), each channel's level mixed in a straight line and squared for the LED, and at the end the colours asked exactly; then the brightness over them, as before.
- A level is the square root of the value of 255, by an 8-step search, rounded; taken at a change only. Checked on the PC over every value: 64 of the 256 come back one lower (no level gives them, the steps of the square being more than one there), which is only ever a fade's first moment; a fade's end is the colours asked, exactly. A fade from 0 to 255 runs 0, 1, 5, 10, 18, 28, 41, 56, 73, 92, 113, 137, 163, 192, 222, 255 at each 20 ms.
- Without the timer (its creation failed) a change is painted at once, and the start says so.

**Built:** the Pico W, the Pico 2 W and the ESP32-S3-Pico (`logs/adr023_build_w.log`, `logs/adr023_build_2w.log`, `logs/adr023_build_esp32.log`), each with no error or warning of the module; `tools/module_graph.py` `VERDICT PASS`. The Pico W's flash 973.7 KB of 1,016 KB, the module 4.1 KB. Its cost, read from the image's symbols: some 0.6 KB of flash (the level, its square, a channel, the fade's step at 216 bytes, and what the change and the look grew by), at `-O0`, more than the draft's guess of a hundred bytes; some 30 bytes of RAM.

**Left:** at the bench, with the owner's word: the cost during the pour on the Pico W (main's image and this one, `pwm3_chain_count=16` live, the motors' late feeds and the charge's tick read after `charge_cycle`), `menu_tour --compare` and `charge_cycle`, and the fade by the owner's eye.
