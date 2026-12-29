# ADR-025: the cup asked for once the throw is judged, and a backlight that follows the status

Status: **Open** 2026-12-29: built on `adr025_gate1` and proven on the ESP32-S3-Pico the day it was drafted ([progress](progress.md)). Left: the owner's look at the backlight, the last section here. Read in the code at `8b5b132b` (main) before it was built; part A's faults shown on v2.1.3 on that unit ("What we know").

## What we want

- **A. "Lift the cup" means the throw is judged.** The unit asks for the cup only once this throw's result is read, on the screen, on the web and in the API. Today it asks some 1 to 1.5 s too early, and a cup lifted then is judged "under".
- **B. The display's backlight can show the charge's status,** in the colour the LEDs show, so it is seen from across the bench. Off by default: a unit that updates does as it did.

## Owner's direction

- 2026-12-29, on issue #170, to its author: "the screen shows "Lift the cup" before that wait is over, and a cup lifted too early is judged as under. That is a bug. I will change it so the cup is only asked for once the result is read." And: "I will add a switch to the charge settings (Colours) so the backlight follows the same colour as the LEDs. It will be off by default, so existing units behave as before."
- 2026-12-29, on a fix first proposed with a new state: "For A, do we need to implement additional state? Or latch in the trickling state longer?" The answer, taken here: the trickling state held longer, no new state.
- 2026-12-29: "Please draft the new ADR to include the A and B."
- 2026-12-29, on the draft's three questions: "No I will only lift the cup when "lift the cup" command is issued."; "Yes, technically waiting for stability is still under the charging state."; "Yes I can do it later." (below, "Settled with the owner").
- 2026-12-29, taken as the approval to build: "Just be aware I will not put any powder in the hopper so you should utilize the simulated scale during the development." And: "The early lift should be made similar to the v1.x firmware, that lift the cup command is issued only if the charge cycle is complete and the conclusion is drawn." That is part A. (v1.21 itself wrote "Remove Cup" a second before its verdict: "What we know".)
- 2026-12-29: "I will go out for a while, and I want you to leave my vision check part at the end of the ADR as the final check, as the rest of your work can be handled by yourself."

## The issue

Issue #170, by a user who runs an A&D FX and a G&G JJ100B and had changed v1.20 for himself:
1. the display in the colour of the button's LED while charging, easier to see away from the scale: **B**;
2. an acceptance threshold apart from the fine stop threshold: not in this ADR (below);
3. a delay before the load is judged, as the JJ100B may not have settled, and no "remove the pan" before that delay is over. v2 has the delay (the scale's lag and settle time); the early "remove the pan" is **A**.

## Why here

Every ADR before it is closed but ADR-005, which waits on its trigger. Both parts are in the charge (`src/services/charge`): A moves a wait and the verdict from one state to the one before it; B is one field and one place that picks the backlight's colour.

## What we know

### A. The cup is asked for before the verdict

**In the code** (`charge_mode.c`):
1. `charge_mode_wait_for_complete()` stops the motors and the timer, closes the gate, runs the precharge, then sets `CHARGE_MODE_WAIT_FOR_CUP_REMOVAL`. The screen, the web and the API say "Lift the cup" (`waiting_for_cup_removal`) from there.
2. `charge_mode_wait_for_cup_removal()` then waits for the scale, one `vTaskDelay` of the slowest lag and the settle time (`charge_controller_verdict_after_s()`), and only then reads the weight and gives the verdict.

v1.21 had the same order, with a fixed 1 s.

**On the unit** (the ESP32-S3-Pico, v2.1.3, simulated scale, 10 a throw, `GET /api/v1/charge` read about every 50 ms; `logs/adr025/run1_two_throws.txt`, this PC only):

| Throw | "Lift the cup" from | Its verdict at | Asked too early by | `last` meanwhile |
|---|---|---|---|---|
| 2 | 12.83 s | 14.31 s | 1.48 s | throw 1, stopped |
| 3 | 34.05 s | 35.55 s | 1.50 s | **throw 2, good** |
| 4 | 55.25 s | 56.72 s | 1.47 s | **throw 3, good** |

That unit's calibration gives 971 + 550 ms = 1.52 s, which the figures match within the reads' spacing. A scale never calibrated (the bench's Pico W) waits the default 0.8 + 0.2 = 1.0 s.

**A longer wait, the same day** (`settle_ms` at 6,500 live, so a wait of 7.47 s; the simulated scale lifts its cup some 6 s after the target; a stop asked over the API as the wait began; `logs/adr025/run2_stop_in_wait.txt`):

| At | What |
|---|---|
| 12.84 s | "Lift the cup", the throw not judged |
| 12.95 s | the stop asked |
| 20.31 s | the throw judged **under, at -150** (the cup off the pan), and only then the unit idle: 7.4 s after the stop |

**What follows from it:**
- **A cup lifted when asked can be judged under.** The verdict takes the reading at the end of the wait, whatever is on the pan: -150 of 10 above.
- **The auto-tuner is given that weight,** an error as large as the target and the cup, as one of its window's 25 throws (`charge_step2_at_rest()`). Read in the code; the tuner was off in the runs.
- **The web shows the last throw's verdict as this one's.** `trickler.js` shows `last.result` for any `waiting_for_cup_removal`, so in the table's bold rows the page says "Good: lift the cup", in green, for a throw not yet judged. The unit's own screen checks the throw's number and shows the live weight.
- **A stop and a motor driver's fault are not read during the wait:** 7.4 s above. By the settings' limits it can be 40 s (a settle time of 30 s, a lag of 10 s).

**Why the trickling state can be held:**
- It already outlasts the motors' stop: the gate's close and the precharge run in it.
- The throw's time is right: the timer has stopped, and `charge_mode_get_elapsed_s()` then gives the time kept. The chart adds no point while that time stands still.
- `in_throw` is true until the verdict today, so what is refused in a throw does not change.
- No client learns a new state, and `charge_cycle`'s order of states is the same.
- One bench tool reads the change of state as the motors' stop: `tools/charge_sim/bench/record.py`. Its throw times would grow by the wait.

### B. The backlight never follows the status

- `charge_mode.c` sets the LEDs' colour in seven places (waiting for zero, charging, good, under, over, a fault, waiting for the cup's return). Each gives the backlight its stored colour, `settings/leds` `backlight_colour`. Two more put every colour back to its default.
- The backlight is an RGB LED on the same strip as the knob's two, painted with them each time: another colour costs nothing more. The 300 ms fade (ADR-023) and the dimming (ADR-019) already cover it.
- PWM3's LEDs follow the knob's first LED, so they show the status already.
- **The charge's record** (`eeprom_charge_mode_data_t`) is 84 bytes since ADR-022, its last field, `precharge_delay_ms`, at 80. It has no tail padding.

## What we do

**One gate:** both parts are small, and proven by the same runs.

### A. The verdict, then the cup

- **The wait and the verdict move to the end of `charge_mode_wait_for_complete()`**, after the gate's close and the precharge. The state stays `charging` until the verdict is given.
- **The order at the verdict:** the LEDs' colour; the result kept (`last`) and the throw's record closed; the throw's end; the state set to `CHARGE_MODE_WAIT_FOR_CUP_REMOVAL`; then the `throw finished` event; then the controller and the tuner given the weight. (As built: the draft had the throw end after the state, which would have let a client read "lift the cup" with `in_throw` still true.) Whoever reads "lift the cup", or is woken by the event, finds this throw's result. The web's wrong verdict goes with it, the page unchanged.
- **The wait is a loop, not one delay:** every 20 ms it reads a stop and a driver's fault, as the pour does. A stop asked in it ends the throw at once as `stopped`, with no verdict; today the verdict is given first, at the wait's end. The precharge before it is not changed (ADR-022: RST is not read meanwhile).
- **How long the wait is does not change,** nor how the weight is judged.
- **`charge_mode_wait_for_cup_removal()`** only waits for the cup.
- **`record.py`** takes the motors' stop from the speeds that `state` gives: the start of the last stretch with both at 0 before the state leaves `charging`.
- **The words:** the schema's `charging` ("a throw pours to the target") and api_v1.md's life of a throw say that it lasts until the verdict.

### B. `backlight_follows_status`

- **A switch in `settings/charge`, group Colours, after the four colours:** "Backlight follows status", off by default. On, the display's backlight takes the status's colour during a charge; off, its own colour, as today.
- **One function in `charge_mode.c` sets the status's colour** and picks the backlight's; the seven places call it. The two that go back to the default colours stay as they are.
- **Appended at the end of the charge's record**, a `bool` at 84: the record is 88 bytes. Every earlier record is read as before and takes the default, off.
- **On the web and the API only,** as the four colours are. The web's form shows it from the schema. No menu row, no menu baseline changes.

**With both:** `docs/releases/next.md`, crediting issue #170; api_v1.md's charge table; the stand-in's recording given the new field.

## Settled with the owner

Each 2026-12-29, on the draft:

1. **A cup lifted before it is asked for is not handled.** The person lifts the cup when the unit says so, and from this gate on it says so only once the throw is judged. A cup lifted earlier all the same is judged as today, "under". An end of its own for such a throw (`cup_lifted`, kept from the tuner) was proposed and not taken.
2. **The screen and the web say "Charging" during the wait:** waiting for the scale to settle is part of charging. No word of its own.
3. **Whether the status's colours read well as a backlight** (by default blue, yellow, green and red) is judged by the owner's eye, as the ADR's last check ("The final check", below).

## How the unit shows it works

One unit is enough (the application layer), whichever has its real scale sending: the bench tools read the cup before they turn a motor. Settings are written live and put back by their reverts, the auto-tuner off for the runs.

- **On the PC:** the build of the three boards; `host_test.py` with the charge record of v1.21 (52 bytes), of v2.0.x (80) and of v2.1.x (84), each read with every field kept and the switch off, stored at 88; `release_records.py --elf`; `module_graph.py`.
- **A, the table above again** (`logs/adr025/follow.py`): `waiting_for_cup_removal` never read with `in_throw` true, nor with `last.throw` other than `throw`; `charging` held for the wait; `elapsed_s` standing still in it.
- **A, a stop in the wait:** with `settle_ms` at 6,500, a stop asked over the API in the wait. The unit is idle within half a second, the throw ended `stopped` (v2.1.3: 7.4 s, "under").
- **B:** a simulated charge with the switch off, then on: the colours sent to the LEDs, read from a test build's log. How they look is the final check.
- **The usual proof:** `menu_tour --compare` (no picture changes), `charge_cycle`, `settings_roundtrip`, `api_check`, each `VERDICT PASS`.
- **A, a driver's fault in the wait** (added as it was built): `tmc fine fault hot` in a lengthened wait. The throw ends `driver_fault`, with no verdict.

## Not in this ADR

- **An acceptance threshold apart from the fine stop threshold** (the issue's second point): declined by the owner on the issue. The reason given there needs correcting: the fine stop threshold is still where the motors stop as well as the tolerance, with the forecast on too (`reached()`, `charge_controller.c`), as in v1.21. At 0.011 the trickler also stops later. If the owner takes it up, it is an ADR of its own.
- A settle time for each scale: the scale's calibration is stored once, and is run again when the scale is changed.
- The precharge's own wait, in which RST is not read.
- **A streaming scale that goes silent while the unit is idle keeps its last weight on show.** Met while this was drafted: the ESP32's A&D was switched off (the owner), and the unit still gave 0.00, so the bench tool's check of the cup passed on an old reading and a run turned the motors. To be looked at on its own.

## The final check: the owner's eye on the backlight

Everything else is proven ([progress](progress.md)). What is left is whether the display reads well with its backlight in the status's colours. The ESP32-S3-Pico (192.168.2.104) runs the build, its switch off as stored.

1. The hopper empty, the A&D on, a cup or nothing on it. The motors turn; the scale is simulated.
2. In a terminal at the repository's root, standing where you can see the display:

   ```powershell
   venv\Scripts\python tools\remote_control\rc_run.py --board esp32s3_pico --mac D0:CF:13:51:18:A4 --most-pour 60 send "setting settings/charge auto_tune=false backlight_follows_status=true" "sim on" "charge 10" "pause 21" "charge stop" "pause 2" "setting settings/charge colour_good=#ff0000" "charge 10" "pause 21" "charge stop" "pause 2" "sim off" "pause 1" "setting settings/charge revert" "setting charge_profiles/0 revert"
   ```

   It takes some 50 s, stores nothing, and puts the unit's settings back at its end.
3. What to see on the backlight, the same as the knob's LEDs:

   | Charge | Waiting for zero | Pouring and settling | "Lift the cup" | The cup away | After the stop |
   |---|---|---|---|---|---|
   | first | blue | yellow, some 11 s | green, some 5 s | blue | white |
   | second (its "good" colour set to red, to show the "over" one) | blue | yellow | red | blue | white |

4. The question: can you read the screen in each of the four? If one is hard to read, say which. The defaults are not changed for it, as every unit has its colours stored; the switch's line in the settings already says to choose a lighter one.

"It reads well" closes the ADR: Built, here and in the index, before its PR.
