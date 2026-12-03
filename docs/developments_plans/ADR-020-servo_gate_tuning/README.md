# ADR-020: the servo gate set up by watching it

Status: **Approved** 2026-12-04, not started (the owner: "Approve, but I won't build it tonight."). Gate 1, the mock-ups, comes first. Written 2026-12-03 at the owner's ask ("Propose the servo gate calibration ADR"), from the gate that ADR-008 handed to ADR-009 and that ADR-009 left out ("The servo gate's tuning is not part of ADR-009"). Its first text is in git, `docs/developments_plans/ADR-009-controller_and_tuning/legacy/README.md`, "A gate: the servo gate tuned by eye". Revised 2026-12-04 with the owner's three requirements and four answers (below). Read in the code at `9b74d079` (main).

## What we want

- **A person with a gate fitted sets it up by watching it, not by typing numbers.** Each shutter's closed and open ends are found with a slider, moving that shutter a little at a time until it is right, and then kept. The speeds are tried by opening and closing the gate.
- **The four ends each on their own** (the owner): each shutter's closing and opening pulse is set alone. A person may have plugged the two servos into each other's outputs, so nothing assumes which shutter is which, or which end is the longer pulse.
- **Nothing snaps.** The person sets the gate half open by hand first. The unit's first pulse is half open, and every move after it is a small step (the owner).
- **No shutter is driven hard into its stop.** A servo told to go past where its shutter stops pushes against the stop for as long as the pulse lasts.
- **No load on the servos while the unit is idle** (the owner): the pulse is cut, so the servos neither hold nor hum.
- **The same on the screen and on the web** (ADR-010's parity), and offered when a unit is set up.

## Owner's direction

- 2026-12-04, the requirements:
  1. "The servo gate calibration shall allow the user to adjust the opening and closing pwm. The user may accidentally swap the connection (L/R) so the four variables shall be individually adjusted."
  2. "I'd like to build some sort of slider, on both mini 12864 and let the user to adjust and tune precisely. The UI shall be designed aligning with the UI/UX guide."
  3. "For safety's sake, I'd ask the user to keep the servo gate at half open position, and in your setup, you shall only move a bit for initial motion."
- 2026-12-04, the answers:
  - The first pulse: the middle of each shutter's stored ends, the gate's own half open.
  - The set-up asks for the gate: a step after Motors.
  - Each end kept exactly where the person puts it, no margin.
  - The pulse at rest: "Cut. The servo should not bear any load in idle so it is safe to disable it, and it won't make humming noise." (handed here by ADR-019, where the owner first asked "Perhaps the servo gate can be turned off?").
- 2026-11-19, during ADR-008's phone checks: "I want you to consider a servo gate tuning feature, perhaps offer that in initial commissioning as well as in the settings menu." Weighed against ADR-008 that day, the owner chose "A gate in ADR-009". ADR-009 then left it out, and it is an ADR of its own here.
- ADR-007, on the ESP32's controller: "Servo gates are not calibrated on this unit, so please only do tiny moves." A real move of a fitted gate is the owner's word.
- ADR-010: what a unit needs without the web is on the screen too.

## Why here

After ADR-019, which gives the unit's idle state that the pulse's cut follows. It touches the gate, its settings, the menu, the web and the set-up. It does not touch the charge, the scale or the auto-tuner.

## What we know

Read in `servo_gate.c`, `chip_servo.h`, `menu_nav.c` and the portal.

- **The settings** (`settings/gate`): Fitted; each shutter's closed and open ends as a share of the PWM's period at 50 Hz, from 0.02 to 0.13 (0.4 to 2.6 ms, past most servos' 1 to 2 ms); the closing and opening speeds in full travels a second. The defaults are shutter 0 closed 0.09 and open 0.05 (1.8 and 1.0 ms), and shutter 1 the other way round, at 3 and 5 travels a second. They are stored in the gate's own EEPROM record. Tuning writes these fields and adds none, so the record is unchanged.
- **Either order works already:** the gate places each shutter between its own open and closed ends, whichever is the longer pulse (`_servo_gate_set_current_state`), and the defaults are mirrored. So a swapped plug is put right by setting the four ends; no setting says which way round.
- **No pulse until the first move:** both pulses start 0 wide (`chip_servo_open`), so a servo is limp from power-on. The gate's first move is set at once, with no ramp (`UNKNOWN_RATIO`). That move is the snap requirement 3 guards against.
- **The gate moves both shutters as one:** a ratio from 0 (open) to 1 (closed), each shutter between its own two ends. No call moves one shutter alone.
- **The screen** (Settings › Servo gate): the four ends are stepped 0.001 at a time (20 µs) in their rows, and each step moves the whole gate to that end (`gate_show_end`), so both shutters move while one is being set. Open, Close and Position are there too.
- **The web** shows the ends as numbers in the settings form. A number typed there takes effect at the gate's next move, so it is not seen as it is set. The web's gate control (Open, Close, how open) moves the gate now.
- **The pulse never stops** once the gate has moved.
- **The move queue** (HANDOVER, the audit's list): a write replaces a move a mode is waiting for (`xQueueOverwrite`), and the mode's wait ends on the other move.
- **Charge mode uses the gate** at the coarse stop (`coarse_stop_gate_ratio`), closes it at a throw's end and on a fault, and opens it at the next throw. A charge is busy (ADR-019), never idle.
- **The set-up's steps** are a list on the unit (`setup.c`: code, wifi, scale, motors, ready, done), drawn by the screen and the web, so a step can be added after Motors.
- **The screen's kinds** (`embedded-ui-design`, rule 5): seven, and a new one needs the owner's word. "A job whose turn acts" (the cup's fill) is the knob moving something, a click to go on, Back to cancel, and a line saying what the knob does. The slider is that kind with a bar.
- **The bench:** the ESP32's controller (the Pico 2 W's) has a gate fitted and not set up. The Pico W's controller has none.

## What we do

**Gate 1: the design, settled with the owner before anything is built.** Mock-ups of both screens (the skills `embedded-ui-design` and `web-ui-design`), for the owner to click through:
- **Before anything moves,** a dialog: set the gate half open by hand, then Continue (Cancel goes back, nothing moved). Continue sends the first pulse: each shutter at the middle of its own stored ends, the gate's half open (1.4 ms on a unit never set up). A gate set half open by hand barely moves.
- **One end at a time, each on a slider:** shutter 0 closed, shutter 0 open, shutter 1 closed, shutter 1 open. Each slider starts where the shutter is now, never at a stored end, so the first motion is a step. Only that shutter moves, a small step a detent, and the other holds still. Input faster than the shutter can follow is dropped, as at the cup's fill.
  - **On the screen:** a job whose turn acts. The title names the end ("Shutter 0 closed"). The figure is the pulse width in µs. A bar under it shows where the pulse lies between 400 and 2,600 µs. The line says what to do ("Turn until it just closes"). A click keeps the end and goes on; Back cancels the walk.
  - **On the web:** the same steps, a slider over the same range with − and + of one step each, the shutter moving as it moves.
  - **The step:** small enough to tune precisely, settled on the mock-ups; today's rows step 20 µs.
  - The shutters are named as the settings name them, Shutter 0 and Shutter 1, by the output they are plugged into. The person sees which one moves.
- **Kept where the person stops,** with no margin added: the person sees the shutter, and the unit does not.
- **Tried, then kept.** At the end the gate opens and closes three times at the stored speeds. The speeds can be changed and tried again. One Save stores the whole record. Back leaves without storing, and the gate goes back to its stored ends at its speeds.
- **The set-up:** a "Servo gate" step after Motors that asks whether a gate is fitted. "No" skips it. "Yes" turns Fitted on and runs the same walk.
- **The numbers stay** in Settings › Servo gate as they are (screen and web), for a person who already knows theirs.
- Refused while a job runs. Today the gate's settings are refused only during a throw (`SETTINGS_REFUSED_IN_THROW`), but a walk that moves the gate does not belong in a purge either.

**Gate 2: the walk built.** As gate 1 settles it, on the screen and on the web, from one table. The gate gets a move of one shutter, in its own module, behind the gate's interface (`gate.h`). The move queue is fixed so that no write ends a mode's wait on a move it did not ask for.

**Gate 3: the pulse cut at idle.** When the unit is idle (ADR-019's state), both pulses go to 0 width: the servos are limp and silent. The next move first sends the pulse the gate last held, then moves from there, so a shutter left where it was does not move, and a knocked one goes back to where the gate thought it was. While a job runs or a person is at the unit, the pulse holds.

## How the unit shows it works

- On the ESP32 in the Pico 2 W's controller, which has the gate fitted, the owner's word first, and only small moves until the owner says the gate's ends are known:
  - the gate set up from the set-up and again from Settings, on the screen and on the web;
  - the first pulse at half open, a gate set half open by hand not moving;
  - each shutter at its own ends, the other still; Back stores nothing; the ends kept across a restart;
  - a simulated charge with the gate: `charge_cycle` passing, the gate closing at the coarse stop as set.
- At idle, both pulses 0 wide (read on the console), the servos silent (the owner's ear); the next move with the shutters left alone moves nothing.
- `menu_tour` with the new pages saved into the baselines, `reach` passing, `settings_roundtrip` and `api_check` passing.
- One unit is enough for the walk (application layer). The one-shutter move and the cut are calls of `chip_servo.h` that exist on both chips (`chip_servo_set` takes both widths), so they are proven on the ESP32, and on a Pico only at the owner's word.

## Not in this ADR

- How the charge uses the gate (`coarse_stop_gate_ratio`, the order of close and precharge): the charge's, unchanged.
