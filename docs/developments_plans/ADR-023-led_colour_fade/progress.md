# ADR-023: progress

## The gate: built 2026-12-04, on `adr023_gate1`, proven on the Pico W; the ADR closed

**What was built** (`src/services/leds/neopixel_led.c`, the module alone):
- The colours asked for (`neopixel_asked`) and those shown (`neopixel_shown`), three lights each. `neopixel_led_set_colour()` records a change and the tick it was asked at, with each channel's level as the eye sees it at the start (from the colours shown, mid-fade too) and at the end; it paints nothing itself. The same colours asked again are painted again as before (a change of the PWM3 chain's count or order shows at once), unless a fade is running.
- The dimming's timer (renamed "LEDs", its callback `neopixel_look`) also runs while a fade does: each look places the colours by the time since the change (300 ms, `NEOPIXEL_COLOUR_FADE_MS`), each channel's level mixed in a straight line and squared for the LED, and at the end the colours asked exactly; then the brightness over them, as before.
- A level is the square root of the value of 255, by an 8-step search, rounded; taken at a change only. Checked on the PC over every value: 64 of the 256 come back one lower (no level gives them, the steps of the square being more than one there), which is only ever a fade's first moment; a fade's end is the colours asked, exactly. A fade from 0 to 255 runs 0, 1, 5, 10, 18, 28, 41, 56, 73, 92, 113, 137, 163, 192, 222, 255 at each 20 ms.
- Without the timer (its creation failed) a change is painted at once, and the start says so.

**Built:** the Pico W, the Pico 2 W and the ESP32-S3-Pico (`logs/adr023_build_w.log`, `logs/adr023_build_2w.log`, `logs/adr023_build_esp32.log`), each with no error or warning of the module; `tools/module_graph.py` `VERDICT PASS`. The Pico W's flash 973.7 KB of 1,016 KB, the module 4.1 KB. Its cost, read from the image's symbols: some 0.6 KB of flash (the level, its square, a channel, the fade's step at 216 bytes, and what the change and the look grew by), at `-O0`, more than the draft's guess of a hundred bytes; some 30 bytes of RAM.

## At the bench, 2026-12-04 (the owner: "Bench ready")

The bench's Pico W (A G&G JJB on it, v2.1.0 before), its settings copied through the console first (`logs/adr023/picow_before`), then `flash` of 2.1.0-6 (`b47729eb`) `VERDICT PASS`, the settings compared after it the same.

- **The cost during the pour:** `settings/leds pwm3_chain_count=16` written live, `charge_cycle` (`VERDICT PASS`, 30.000 for 30, the cup read before and after, `logs/rc/20261204_213627_charge_cycle.log`), then `motor`: **no underrun on either motor** (coarse 116,501 steps made, fine 946,910, `coarse_underruns=0 fine_underruns=0`); `stats`: `charge_tick_us=194/71` (most/mean), `charge_reading_us=617/220`, `charge_fit_late=0`, `heap_failed=0`; the timer's task's stack 752 bytes never touched. The chain put back by its revert (2, stored). With no late feed there was nothing for main's image to be compared against, and it was not run.
- **`menu_tour --compare tests/menu_baseline/pico_w`** (the inversion off for it and put back): every page as its baseline but two, the Charge page and the powders' list, which show the load the unit has chosen since the baseline was saved (Load 308 and AR2208 for 6.5CM and AR2209: `logs/adr023/tour_differs.png`), the difference AGENTS.md records and leaves; nothing of this change draws on the screen.

- **The fade by the owner's eye:** the lights held lit (`leds lit`), LED 1 and 2 written live to red, green, blue and white 3 s apart and put back by their revert, then a `charge_cycle` (`VERDICT PASS`, 30.000 for 30): blue, yellow, the verdict's colour, blue again at the cup's lift; `leds auto` after, the LEDs' settings as stored. The owner: "Looks good".

## On the ESP32-S3-Pico, 2026-12-04 (the owner: "Can you run the same test on ESP32")

In the Pico 2 W's controller, with the A&D, and **its servo gate enabled and moving through each charge** (the owner: "I want you to enable the servo gate during the run to keep it closer to the real life"). Its settings copied through the console first (`logs/adr023/esp32_before`), `flash` of 2.1.0-6 (`b47729eb`) `VERDICT PASS`, the settings compared after it the same.

- **The cost during the pour:** `pwm3_chain_count=16` and Load 1's powder (AR2209, its stored NewProfile7 has no gains) written live, `charge_cycle` `VERDICT PASS` (30.000 for 30, the cup 0.0 before and after, the gate's pulses on at the start and let go at the end, `logs/rc/20261204_214220_charge_cycle.log`), then `motor`: **no underrun on either motor** (coarse 70,905 steps, fine 1,163,687); `stats`: `charge_tick_us=573/25`, `charge_reading_us=1899/120`, `charge_fit_late=0`, `heap_failed=0`. The chain and the load put back as stored.
- **`menu_tour --compare tests/menu_baseline/pico2_w`:** three pages differ, none drawn by this change. The Charge page and the powders' list are pixel for pixel this controller's tour on v2.1.0 at 18:43 the same day; the Servo gate page differs from the baseline, saved with no gate fitted, and from 18:43's only in its Shutters row, where the gate stood (Closed now, Open then; `logs/adr023/esp32_gate_page.png`).
- **The fade by the owner's eye:** as on the Pico W, the colours 3 s apart, then a `charge_cycle` (`VERDICT PASS`) with the gate moving. The owner: "Looks good". Asked why the gate closed before the throw's end: this controller stores `coarse_stop_gate_ratio=0.5`, so at the coarse stop the gate goes half closed, then closed at the throw's end; nothing of the test.

## Closed

Built 2026-12-04: nothing left. Proven on the Pico W, whose PIO's wait is the case of a paint against the chip, and at the owner's ask on the ESP32-S3-Pico with its gate moving. The Pico 2 W built.
