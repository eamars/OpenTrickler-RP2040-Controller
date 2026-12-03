# ADR-019: the unit's state (busy, attended, idle), the G&G left free, the LEDs dimmed, and the web's zero

Status: **Built**: closed 2026-12-04 with gate 3 ([progress](progress.md)). Approved by the owner 2026-12-03 ("Yes you shall start working on the ADR-019"), started while ADR-018 is open at its gate 3, at the owner's word. **Re-gated the same day** ("Looks good") on gate 1's measurements ([progress](progress.md)): the asks block the scale's own keys, the tare among them, and not the zero the unit sends. Written 2026-12-03 from [issue #153](https://github.com/eamars/OpenTrickler-RP2040-Controller/issues/153) (a user's G&G JJ100B), which the owner took up (2026-12-01). Read in the code at `c1b32ccf` (main). **Widened the same day** (the owner: "generalize your solution as I think we could utilize the same mechanism for LEDs"; then "I need you to consider state transition too ... Please note those into the ADR, then start working on it"): one state of the unit that each part follows, the scale's asks its first user, the LEDs its second. **Gate 1 built 2026-12-03** ([progress](progress.md)); the owner's real throw opted out on the proof that the throw is unchanged. **Gate 2 built 2026-12-04** ([progress](progress.md)), shown on the Pico W and the ESP32-S3-Pico, the Pico 2 W skipped by the owner's word. **Gate 3 built 2026-12-04**, shown on the stand-in and the ESP32-S3-Pico; the ADR closed.

## What we want

- **One state of the unit, busy, attended or idle, that each part follows** (the owner), worked out from what holds the unit, so nothing can be left in the wrong one: the scale's asks first, the LEDs next, other parts later.
- **The scale's own keys work whenever the unit does not need its weight:** its tare, its calibration, its unit. Today the G&G is asked four times a second from the start to power-off, and its keys do nothing. The only way to calibrate it is to switch the unit off.
- **Stopping the asks never leaves a task waiting** (the owner): whatever waits for a reading gets one, and never one from before the quiet.
- **A zero from the web while a throw waits for zero,** as the screen and the API already take one. A strain-gauge scale's zero creeps, a throw then waits for a zero that never comes, and the web's Zero is greyed out the whole time a charge runs.

## Owner's direction

- 2026-12-03, the state: "I would like to propose the trickler state, idle, or busy. (and maybe other states that can be added later) ... In idle state, the scale poll shall stop, and turn off the LED automatically. Perhaps not a sharp off, but dimed until off ... I want the wifi to be always accessible where possible and if the scale is set to stream mode then just leave it. Perhaps the servo gate can be turned off? Busy state: the current state, everything should be resumed." The agent's answer, taken: three states, derived, never set; the servo gate's pulse left to ADR-020. Then: "I need you to consider state transition too, i.e,. what could cause the state to transit from one state to another."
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

### The unit's state

Three states, worked out from what holds the unit at that moment; no task sets one, so none can be left set. Nothing of it is stored: a restart starts attended.

| State | When | What follows it |
|---|---|---|
| **Busy** | a job runs: a charge (with its fault until acknowledged), a purge, a calibration, an update's upload, download or install | the scale asked; the LEDs as today; the motors enabled (as today: only a job enables them) |
| **Attended** | no job, and a person has done something at the unit or over the network within the attended time | the scale asked only while its weight is wanted (gate 1); the LEDs as today |
| **Idle** | no job, and nothing for the attended time | the scale not asked (an asked make only); the LEDs dimmed until off (gate 2) |

Wi-Fi, the web and the console stay up in every state. A scale that streams is never asked, so no state changes it. The servo gate's pulse is not cut here: an unpowered shutter can be knocked, and the first pulse then snaps it back; that is ADR-020's, where a gate is first fitted and watched.

**What moves it** (the attended time: 5 minutes in gate 1, the person's setting from gate 2):

| From | To | Caused by |
|---|---|---|
| any | busy | a job begins, however asked: at the screen, over the API, from the console |
| busy | attended | the job ends: done, stopped, or its fault acknowledged. The attended time runs from its end |
| attended, idle | attended | a person at the unit: a turn or a press of the knob, the reset button (the console's `press` and the web's mirror of the screen are presses too) |
| attended, idle | attended | a write over the network that the server takes: a POST, PATCH, PUT or DELETE past the PIN's guard (an agent's hello among them) |
| attended, idle | attended | a fault the unit finds while no job runs: a motor driver found not OK by its read each second |
| attended | idle | the attended time passed with none of the above |
| (start) | attended | the unit starts: someone has just turned it on. The time runs from the start |

**What does not move it:** a read over the network (a GET, the event stream, a page left open), the update's poll, the Wi-Fi joining or leaving, the scale's frames, the console's reads (`state`, `stats`). An agent reading the unit, or a web page left open, does not keep it lit. **An explicit read of the weight** (`GET /api/v1/scale`, `state`, a screen showing the weight) wants the scale's weight (gate 1) but is no person's attention.

### Gate 1: the state, and the G&G asked only while busy or its weight is wanted (Built)

- **The state** in `activity` (which holds the job already, and requires only FreeRTOS): busy from its job, attended from the last time a cause above was marked (`activity_attend()`, from any task: a tick count, no lock, no queue), idle otherwise. The causes are wired where they happen: the menu's input, the HTTP server's write past the PIN's guard, the motors' read finding a driver not OK, a job's end, the start. The console's `state` gives it (`unit=busy|attended|idle`).
- **The scale's want**, all in the scale's module, so no reader or waiter changes:
  - A wait for a reading (`scale_block_wait_for_next_measurement`, `scale_take_new_measurement`) wants the weight while it waits, and an explicit read wants it for 5 s after. A busy unit always asks.
  - The event stream's change test and the charge's status (the Trickler page's weight) read the weight without wanting it: a page left open does not block the scale's keys, the issue's own complaint.
  - **No waiter starved:** a waiter marks its want before it blocks; the reader, with no asks to make, looks at the want every 20 ms in place of its 1 s wait for a byte. The semaphore's give is taken away when the asks stop, so "the next reading" is always one asked after the want. A wait given no time limit is woken the same way.
  - The first reading after a quiet comes one ask later, as any reading does; the gap is not counted in the scale's rhythm.
  - A weight not asked for reads as none: `null` in the API, "no reading" on the screen, as a scale that sends nothing reads. The G&G shows its own on its display meanwhile.
  - **An explicit read after a quiet** (the API's `GET /api/v1/scale`, the console's `state`) waits for one reading asked since, at most 1 s, counting readings rather than taking the waits' semaphore, so it never takes a job's reading; the screen's row only marks its want and shows the reading at its next draw. A read with no quiet before it does not wait.
  - No figure of the bench's scale is built in: the 5 s is a hold for a person's reads, and the asks stay 250 ms.
- The console's `scale ask off` stays, for a test: the asks stopped whatever is wanted, until `scale ask on`.

### Gate 2: the LEDs dimmed when idle (Built)

- A brightness the LEDs' code applies over whatever colours are current, never colours sent to dim them: waking puts back what the colours are now, by construction (ADR-007 met a network LED left dark by a dropped command). Dimmed over a few seconds, not cut; back on waking over half a second, not cut either (the owner, 2026-12-03: "Can you make the light smooth transition as well?"); the fade even as the eye sees it.
- **The first touch only wakes:** a turn or a press on a unit whose LEDs are dimmed lights it and does nothing else, as a press ends an agent's hello today. The reset button still stops a job (none runs while idle).
- **A setting:** "Dim when idle: after N minutes, or never", the attended time, in the display's or the LEDs' record: a field appended, the EEPROM's rules (AGENTS.md). Its default: 5 minutes (the owner, 2026-12-03, choosing it over 15 minutes and never), gate 1's attended time.

### Gate 3: the web's Zero while a throw waits for zero (Built)

Enabled in `zeroing`, as on the screen; disabled while a throw pours and while the unit waits for the cup (a zero there would start a throw on a bare pan). The API's rule stays, and the page shows its refusal ("zero at the unit"). The web only.

**Dropped:** the zero sent in a quiet (the first gate 1). No serial zero was lost through the asks; it comes back only if one is. The README's "(unreliable)" comes off once gate 1's proof counts the unit's zero.

## The issue, point by point

| The issue | What answers it |
|---|---|
| `!p` is sent from power-on, "even when the readings are not needed" (the scale's LED blinking) | Gate 1: no asks while nothing wants the weight |
| The scale's keys (tare, calibration, unit) do nothing while it is asked | Gate 1, whenever no job runs and no person reads the weight at the unit, in the API or on the console; the Trickler page left open no longer holds it |
| 1) No way to calibrate the scale while the unit is on | Gate 1: the scale's own CAL key at an idle unit. Mid-session: end the charge, then calibrate at the scale. The unit sends no calibration (`!q`): the scale's key does it |
| 2) A throw waits for a zero that crept away, and the scale's tare does not work | During a charge the asks must run, so the scale's key stays blocked; the unit's zero goes through them: the screen's Zero (today) and the web's (gate 3). A creep past the API's band is refused on the web with "zero at the unit"; the screen's Zero takes it |
| The web's Zero is greyed out while the charge waits for zero ("potentially a bug?") | Gate 3 |

## How the unit shows it works

All on the Pico W with the G&G read. This is application-layer work, so one unit is enough (AGENTS.md).
- **Gate 1:**
  - The state through each transition above, read from `state`: a charge (busy), its end (attended), 5 minutes untouched (idle), a knob turn, a write over the network, a restart (attended); a GET, the event stream and an open page leaving it idle.
  - At the idle main menu, with the web's Trickler page open, the scale's own tare, CAL and unit keys work (the owner's hand).
  - The set-up's scale step and Settings › Scale show the weight live; it reads none 5 s after they close.
  - A charge on the G&G: its zero waited for and found from fresh readings, every reading's rhythm as today's (`scale_frames`), the owner's real throw.
  - 10 zeros from the unit during a charge's wait for zero, each counted from the reading with the owner's weight put on or taken off: all taken, and the README's "(unreliable)" removed.
  - On the simulated scale and the A&D: `charge_cycle`, `menu_tour --compare` and `api_check` pass, and the A&D's frames are as today's.
- **Gate 2:** the LEDs dimmed after the attended time and lit again by each cause above; the first touch only wakes (`reach` and `menu_tour` pass); a charge's colours never dimmed; the setting stored and read back across a restart, an earlier version's record read (`tests/host_test.py`, `tests/release_records.py`).
- **Gate 3:** on the stand-in (`tests/web_test.py`), the page's Zero enabled in `zeroing` and disabled while pouring and waiting for the cup. On the unit, a drift put right from the web while a throw waits for zero, and the throw starts; one past the band refused, with the page's words.

## Not in this ADR

- An automatic tare when the zero creeps: auto tare was dropped by ADR-002.
- A zero over the API past its band: the API's rule (review S3) stands.
- Anything for the JJ223BF's own calibration (the owner).
- The servo gate's pulse cut while idle: ADR-020.
- The asks' rate during a charge: a slower G&G would read a throw later.
