# ADR-019: a G&G left free when nothing needs its weight, and its zero from the web

Status: **Open**: approved by the owner 2026-12-03 ("Yes you shall start working on the ADR-019"), started while ADR-018 is open at its gate 3, at the owner's word. **Re-gated the same day** ("Looks good") on gate 1's measurements ([progress](progress.md)): the asks block the scale's own keys, the tare among them, and not the zero the unit sends. Written 2026-12-03 from [issue #153](https://github.com/eamars/OpenTrickler-RP2040-Controller/issues/153) (a user's G&G JJ100B), which the owner took up (2026-12-01). Read in the code at `c1b32ccf` (main).

## What we want

- **The scale's own keys work whenever the unit does not need its weight:** its tare, its calibration, its unit. Today the G&G is asked four times a second from the start to power-off, and its keys do nothing. The only way to calibrate it is to switch the unit off.
- **Stopping the asks never leaves a task waiting** (the owner): whatever waits for a reading gets one, and never one from before the quiet.
- **A zero from the web while a throw waits for zero,** as the screen and the API already take one. A strain-gauge scale's zero creeps, a throw then waits for a zero that never comes, and the web's Zero is greyed out the whole time a charge runs.

## Owner's direction

- 2026-12-03, re-gated: "Looks good. Also, I think there are code in the code base will wait for certain number of measurements. I want you to make sure that you are stopping the scale without blocking the task due to starving. Also, can you re-read the issue to make sure our solution will address the issue?"
- 2026-12-03, the test that showed it: "I put a 50g weight on it. And I just pressed the front panel tare key, it beeped but nothing happens. This is the typical zero failure I'm talking."
- 2026-12-03, the cause: "There is a controller design failure in most G&G scales, where if we are keep transmitting !p ... will clog up the G&G controller. Causing some command discarded, from both front screen and serial, zero included." The README marks the G&G's zero from the unit "(unreliable)".
- 2026-12-03, the bench's scale: "I'm using G&G JJ223BF, for which isn't idential to the JJ100B the most people uses. so any measurement from my units are for reference only. If possible I don't want to hard code measurement from my unit in the production code. Some margin should always be expected." And: it calibrates itself at any time; "You don't need any special design around it as this unit is not recommended due to the very long measurement lag." C3 stays 6.
- 2026-12-03: no comment to the issue's reporter ("No need to post").
- 2026-12-01, on the issue: "That's a good idea. I will pick this one ... This change will only be charged into v2.x branch."
- ADR-010: the scale's calibration from the unit was removed ("no scale supports that"). ADR-002: auto tare was dropped.

## Why here

After ADR-018, which is open at its gate 3: started at the owner's word. This ADR touches the scale's reader, its readers and the web page, and not the charge's control.

## What we know

**Measured on the bench's JJ223BF** (a reference, [progress](progress.md)):
- While the reader asks every 250 ms, the scale's own tare key is not taken ("it beeped but nothing happens"), twice; with the asks stopped it is taken.
- The unit's zero (`!t`) while the reader asks: taken twice of twice (0.2 s and 5.1 s). The unit command (`!s`): 100 of 100 taken.
- The JJ223BF calibrates itself now and then (`C-----H` in place of a weight, until it ends); nothing is designed for it.

**Who asks.** Only the G&G has a `request`: `!p` every 250 ms, sent by the scale's one reader (`scale_reader.c`) from the start. Every other make streams by itself and is untouched.

**Who waits for a reading, and how** (read in the code):
- `scale_block_wait_for_next_measurement(ms)` takes the scale's binary semaphore, given at each reading. Callers: the charge waiting for zero (300 ms each, 10 readings 300 ms apart), the pause's steady readings (`CHARGE_STEADY_SPACING_MS`), the cup's removal and return (200 ms each), the calibration's watches (`CALIBRATION_READING_WAIT_MS`, and its waits of `wait_ms`). Each has a time limit today; given 0 the call waits for ever, and nothing passes 0 now.
- `scale_take_new_measurement()`, the same semaphore without waiting: the pour's 1 ms loop.
- **The semaphore keeps one reading's give.** After a quiet, the first wait would take the give of the last reading before the quiet, however old, as a new reading.
- `scale_get_usual_interval_ms()`: the scale's rhythm, the median of the last 16 gaps between readings (ADR-013). The pour's pause and lost-scale clocks are built from it, and they start at the pour, after the zero's 10 fresh readings. A quiet's gap would be counted as one interval.
- `scale_get_current_measurement()`: the last reading, however old. Readers: the screen's pages with a weight (the Scale page's reading row, the job screens), the API's `GET /api/v1/scale` (the set-up's scale step reads it every 700 ms: "a weight that moves as you touch the pan shows the scale talks"), the charge's status (the Trickler page's weight, through the event stream), the event stream's change test (every tick while a client follows it), and the console's `state`.

**The zero while a throw waits for zero:** the screen offers Zero there; the API takes it to put right a drift, within 5 times `zero_mean_margin`, refusing beyond with `409 weight_off_zero`; the web page disables its Zero whenever a charge runs (`trickler.js`).

## What we do

**Gate 1: the G&G asked only while its weight is wanted.** Every rule here is in the scale's module, so no reader or waiter changes:
- **What wants a weight:** a wait for a reading (`scale_block_wait_for_next_measurement`, `scale_take_new_measurement`) for as long as it waits, and an explicit read of the weight for 5 s after it: `GET /api/v1/scale`, the console's `state`, the screen's pages that show a weight. A job reads or waits on every reading, so a charge, a purge and a calibration keep the scale asked from end to end.
- **What does not:** the event stream's change test and the charge's status at idle (the Trickler page's weight while no job runs). Otherwise a web page left open would keep the scale's keys blocked, which is the issue's own complaint (below). The G&G shows its weight on its own display meanwhile.
- **Never starved:** a waiter marks its want before it blocks, and the reader, waiting with no asks, is woken by it at once rather than at its next timeout. The semaphore's give is taken away when the asks stop, so "the next reading" is always one asked after the want. A wait given no time limit is woken the same way.
- **The first reading after a quiet** comes one ask later, as any reading does; the gap is not counted in the scale's rhythm.
- **A weight not asked for** longer than the 5 s reads as none: `null` in the API, "?" on the screen, as a scale that is not known reads.
- No figure of the bench's scale is built in: the 5 s is a hold for a person's reads, and the asks stay 250 ms.

**Gate 2: the web's Zero while a throw waits for zero.** Enabled in `zeroing`, as on the screen; disabled while a throw pours and while the unit waits for the cup (a zero there would start a throw on a bare pan). The API's rule stays, and the page shows its refusal ("zero at the unit"). The web only.

**Dropped:** the zero sent in a quiet (the first gate 1). No serial zero was lost through the asks; it comes back only if one is. The README's "(unreliable)" comes off once gate 1's proof counts the unit's zero.

## The issue, point by point

| The issue | What answers it |
|---|---|
| `!p` is sent from power-on, "even when the readings are not needed" (the scale's LED blinking) | Gate 1: no asks while nothing wants the weight |
| The scale's keys (tare, calibration, unit) do nothing while it is asked | Gate 1, whenever no job runs and no person reads the weight at the unit, in the API or on the console; the Trickler page left open no longer holds it |
| 1) No way to calibrate the scale while the unit is on | Gate 1: the scale's own CAL key at an idle unit. Mid-session: end the charge, then calibrate at the scale. The unit sends no calibration (`!q`): the scale's key does it |
| 2) A throw waits for a zero that crept away, and the scale's tare does not work | During a charge the asks must run, so the scale's key stays blocked; the unit's zero goes through them: the screen's Zero (today) and the web's (gate 2). A creep past the API's band is refused on the web with "zero at the unit"; the screen's Zero takes it |
| The web's Zero is greyed out while the charge waits for zero ("potentially a bug?") | Gate 2 |

## How the unit shows it works

All on the Pico W with the G&G read. This is application-layer work, so one unit is enough (AGENTS.md).
- **Gate 1:**
  - At the idle main menu, with the web's Trickler page open, the scale's own tare, CAL and unit keys work (the owner's hand).
  - The set-up's scale step and Settings › Scale show the weight live; it reads none 5 s after they close.
  - A charge on the G&G: its zero waited for and found from fresh readings, every reading's rhythm as today's (`scale_frames`), the owner's real throw.
  - 10 zeros from the unit during a charge's wait for zero, each counted from the reading with the owner's weight put on or taken off: all taken, and the README's "(unreliable)" removed.
  - On the simulated scale and the A&D: `charge_cycle`, `menu_tour --compare` and `api_check` pass, and the A&D's frames are as today's.
- **Gate 2:** on the stand-in (`tests/web_test.py`), the page's Zero enabled in `zeroing` and disabled while pouring and waiting for the cup. On the unit, a drift put right from the web while a throw waits for zero, and the throw starts; one past the band refused, with the page's words.

## Not in this ADR

- An automatic tare when the zero creeps: auto tare was dropped by ADR-002.
- A zero over the API past its band: the API's rule (review S3) stands.
- Anything for the JJ223BF's own calibration (the owner).
- The asks' rate during a charge: a slower G&G would read a throw later.
