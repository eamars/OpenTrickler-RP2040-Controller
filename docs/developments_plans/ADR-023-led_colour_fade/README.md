# ADR-023: the LEDs fade from one colour to the next

Status: **Built** 2026-12-04, its one gate proven on the Pico W and seen by the owner ("Looks good"; [progress](progress.md)). Approved the day it was drafted ("Approve, 300 ms"): one 300 ms fade for every change, the charging colour's included.

## What we want

- **A change of the LEDs' colour fades, as their dimming does.** Today a colour is painted at once: blue to yellow at a throw's start, yellow to green, red or yellow at its verdict, back to blue at the cup's lift. The dimming at idle fades (ADR-019, gate 2); the colours should move the same way.
- **The fade never gets in the way of a charge.** The colours change at the charge's phases, and a fade must not run into the work of the phase it starts.

## Owner's direction

- 2026-12-04: "similar to the slow transition of dimming of LEDs, can we apply the smooth transition of Neopixel LEDs between colours?"
- 2026-12-04, on the first proposal (one 300 ms fade for every change): "Most colour transitions are between states during phases of charging, for which shouldn't overlap with the charging time. I'd like you to evaluate a suitable fade time." The evaluation is below, under "What we know"; it recommends 300 ms.
- 2026-12-04: "Yes, draft it".
- 2026-12-04, on the draft: "Approve, 300 ms".
- 2026-12-04, watching the fades at the bench: "Looks good".

## Why here

Every ADR before it is closed. It touches the LEDs' module alone (`src/services/leds`): nothing stored, no setting, no caller changed, no screen.

## What we know

**Where the colours change** (`src/services/charge/charge_mode.c`, read 2026-12-04). Every change goes through `neopixel_led_set_colour()`, which paints at once; all its callers are the charge mode's, and the LEDs' settings' write (`led_settings_apply`) paints the stored colours when no mode has the LEDs. The charge's colours by default: not ready blue, charging yellow (the same setting as "under"), normal green, over red.

| The change | When | What follows it before the next change |
|---|---|---|
| default to not ready | the charge's start (`charge_mode_wait_for_zero`; after the cup's return it asks the blue already shown) | the zero's wait: 10 steady readings 300 ms apart, at least 2.7 s |
| **not ready to charging** | the zero is steady; **the pour starts in the same millisecond** (`charge_mode_wait_for_complete`) | the throw |
| charging to the verdict | after the verdict's wait, once the throw has landed (`charge_mode_wait_for_cup_removal`) | the cup lifted by the person, then 5 readings 300 ms apart below the lift: at least 1.2 s and the person's reaction |
| the verdict to default, then not ready | the cup lifted: the two calls back to back | the person returning the cup, then the zero's wait |

So three of the four changes fall between phases, with seconds before anything else happens: any fade up to 500 ms is over long before. **One falls inside the pour: not ready to charging.** The pour starts in the millisecond the colour is asked for, so any fade but none overlaps its start.

**How long a throw's start lasts.** The coarse tube runs first, the fine tube and the stop come after it:
- the owner's real throws on the ESP32 (ADR-007, gate 7; `logs/adr007/gate7_bench/esp32_throws.json`, 42.5 gr): the coarse tube 4.6 to 5.9 s, the throw 5.8 to 9.1 s;
- simulated throws in the logs: the coarse tube 1.5 s at the shortest.

A fade of 300 ms ends within the first 7 % of the owner's coarse runs and the first 20 % of the shortest simulated one: with more than half the coarse run as margin, long before the fine tube and the stop, the part of a throw whose timing matters.

**What a fade costs while it runs** (read from the code; not measured):
- the dimming's timer looks every 20 ms (`NEOPIXEL_DIM_LOOK_MS`) in FreeRTOS's timer task, at priority 31 (`configTIMER_TASK_PRIORITY`), above the motors' task (10) and the job task that runs the charge (6). It paints only while a fade runs: 15 paints in 300 ms;
- on the RP chips a paint is the 12864's 3 LEDs (24 bits each) into one PIO state machine and PWM3's chain (1 to 16 LEDs, 32 bits each with a white) into another, each with an 8-word queue (`ws2812.pio`, the TX FIFO joined). At the default 2 LEDs on PWM3 nothing waits: about 0.2 % of the CPU while the fade runs. With 16 RGBW LEDs, the setting's most, the last 8 wait for room, some 320 µs a paint in `pio_sm_put_blocking`, a spin at priority 31: for the fade's 300 ms the motors' millisecond feed and the charge's millisecond tick can be late by up to a third of a millisecond, once in 20 ms;
- on the ESP32 a put gathers the word and a timer sends the frame by the RMT (`chip_leds_esp32s3.c`): a paint waits for nothing;
- the dimming has never painted during a pour: a charge is busy, so its lights are lit and the timer returns at once. This overlap is new.

**What a fade looks like.** Under some 100 ms a change reads as a jump; 200 to 300 ms reads as one smooth move, the usual length for a change of state; the dimming's fade in is 500 ms, where nothing waits on it. At 20 ms a look, 300 ms is 15 steps. The verdict's colour is a signal at the bench and should come soon; the screen shows the verdict at once either way.

**How the dimming does it** (ADR-019, gate 2): the colours last asked for, a brightness from 0 to 255 over them applied squared (a level as the eye sees it, so the fade looks even rather than holding bright and dropping at its end), the 20 ms timer stepping the brightness and painting, all under the LEDs' mutex; a look that finds the mutex held waits for no one, the next one tries again.

## What we do

**One gate.**

- **One fade of 300 ms for every change of colour**, a constant beside the dimming's (`NEOPIXEL_COLOUR_FADE_MS`), no setting.
- **Two sets of colours:** those asked for, and those shown. `neopixel_led_set_colour()` records the new colours and when they were asked, and paints nothing itself; the 20 ms timer moves the shown colours towards the asked ones and paints.
- **The fade is by the clock, not by the looks:** each look paints where the fade is at that moment from the time it was asked, so a look skipped on a held mutex does not stretch it.
- **A change during a fade starts from the colours shown**, not from the last ones asked: the verdict to default to not ready, two calls back to back at the cup's lift, is one fade from the verdict to blue.
- **The colours are mixed as the eye sees them,** as the dimming is: each channel's level the square root of its value, mixed in a straight line, squared again for the LED. The roots are taken once at each change, not at each look.
- **The brightness stays over the colours,** applied as today: a fade of the colours and a fade of the dimming run together.
- **The start paints at once**, as today. With no timer (its creation failed, today "they stay lit"), each change paints at once: a colour is never lost for want of a fade.
- **Nothing else changes:** the callers, the settings, the console's `leds`, the screen.

## How the unit shows it works

- **The cost during the pour, on the Pico W** (its PIO's wait is the case; the ESP32's paint waits for nothing): `charge_cycle` with `settings/leds pwm3_chain_count=16` written live and put back by its revert, main's image and this one, each read for the motors' late feeds (`motor`) and the charge's tick (`stats`, `charge_tick_us`). Passes when this image's late feeds are main's; the tick's figures reported beside main's.
- **The usual proof:** the build of the three boards, then `menu_tour --compare` and `charge_cycle` on the unit on the probe, each `VERDICT PASS`. No menu baseline changes.
- **The fade by the owner's eye**, at the bench: a simulated charge through each of its changes, the throw's start among them. Passes on the owner's word.

## Settled with the owner

- **The fade's length:** 300 ms (2026-12-04: "Approve, 300 ms"). 200 ms would have shortened the overlap with the pour; 500 ms, the dimming's fade in, would have been softer.
- **The fade into the charging colour is faded as the rest,** inside the coarse tube's first 300 ms, its cost checked as above (the question put with the approval: "one 300 ms fade on every change, the charging colour included"). Painting it at once would have made the one change the person watches the only one that jumps; holding the pour back for the fade would have added 300 ms to every throw.

## Not in this ADR

- A setting for the fade's length, or the dimming's.
- The colours themselves, and which phase has which: the charge's settings, as today.
- The PIO's wait at priority 31 on a chain of 16 LEDs for a paint outside a fade: as today, every paint of the dimming.
