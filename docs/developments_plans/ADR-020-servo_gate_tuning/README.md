# ADR-020: the servo gate set up by watching it

Status: **Draft**, a proposal for the owner. Written 2026-12-03 at the owner's ask ("Propose the servo gate calibration ADR"), from the gate that ADR-008 handed to ADR-009 and that ADR-009 left out ("The servo gate's tuning is not part of ADR-009"). Its first text is in git, `docs/developments_plans/ADR-009-controller_and_tuning/legacy/README.md`, "A gate: the servo gate tuned by eye". Read in the code at `9b74d079` (main).

## What we want

- **A person with a gate fitted sets it up by watching it, not by typing numbers.** Each shutter's closed and open ends are found by moving that shutter a little at a time until it is right, and then kept. The speeds are tried by opening and closing the gate.
- **No shutter is driven hard into its stop.** A servo told to go past where its shutter stops pushes against the stop for as long as the pulse lasts, which is the whole time the unit is on.
- **The same on the screen and on the web** (ADR-010's parity), and offered when a unit is set up if it has a gate.

## Owner's direction

- 2026-11-19, during ADR-008's phone checks: "I want you to consider a servo gate tuning feature, perhaps offer that in initial commissioning as well as in the settings menu." Weighed against ADR-008 that day, the owner chose "A gate in ADR-009". ADR-009 then left it out, and it is an ADR of its own here.
- ADR-007, on the ESP32's controller: "Servo gates are not calibrated on this unit, so please only do tiny moves." A real move of a fitted gate is the owner's word.
- ADR-010: what a unit needs without the web is on the screen too.

## Why here

Proposed after ADR-019, or before it at the owner's word. It touches the gate, its settings, the menu, the web and the set-up. It does not touch the charge, the scale or the auto-tuner.

## What we know

Read in `servo_gate.c`, `menu_nav.c` and the portal.

- **The settings** (`settings/gate`): Fitted; each shutter's closed and open ends as a share of the PWM's period at 50 Hz, from 0.02 to 0.13 (0.4 to 2.6 ms, past most servos' 1 to 2 ms); the closing and opening speeds in full travels a second. The defaults are shutter 0 closed 0.09 and open 0.05, and shutter 1 the other way round (0.05 and 0.09), at 3 and 5 travels a second. They are stored in the gate's own EEPROM record. Tuning writes these fields and adds none, so the record is unchanged.
- **The gate moves both shutters as one:** a ratio from 0 (open) to 1 (closed), each shutter between its own two ends (`_servo_gate_set_current_state`). No call moves one shutter alone.
- **The screen** (Settings › Servo gate): the four ends are stepped 0.001 at a time in their rows, and each step moves the whole gate to that end (`gate_show_end`), so both shutters move while one is being set. Open, Close and Position are there too.
- **The web** shows the ends as numbers in the settings form. A number typed there takes effect at the gate's next move, so it is not seen as it is set. The web's gate control (Open, Close, how open) moves the gate now.
- **The pulse never stops** once the gate has moved: a shutter set past its stop strains its servo from then on.
- **The move queue** (HANDOVER, the audit's list): a write replaces a move a mode is waiting for (`xQueueOverwrite`), and the mode's wait ends on the other move.
- **Charge mode uses the gate** at the coarse stop (`coarse_stop_gate_ratio`), closes it at a throw's end and on a fault, and opens it at the next throw.
- **The set-up's steps** are a list on the unit (`setup.c`: code, wifi, scale, motors, ready, done), drawn by the screen and the web, so a step can be added after Motors.
- **The bench:** the ESP32's controller (the Pico 2 W's) has a gate fitted and not set up. The Pico W's controller has none.

## What we do

**Gate 1: the design, settled with the owner before anything is built.** Mock-ups of both screens (the skills `embedded-ui-design` and `web-ui-design`), for the owner to click through. Proposed:
- **One shutter at a time.** "Set up the gate" walks shutter 0 closed, shutter 0 open, shutter 1 closed, shutter 1 open. At each, only that shutter moves, a step for each detent or each tap of − or +, and the other holds still. Each step is small and the move is slow, so a shutter meets its stop gently.
- **Where it just closes.** The person stops at the point where the shutter just closes, and the end is kept there. No margin is added by the unit: the person sees the shutter, and the unit does not.
- **Tried, then kept.** At the end the gate opens and closes three times at the stored speeds. The speeds can be changed and tried again. One Save stores the whole record. Back leaves without storing, and the gate goes back to its stored ends.
- **The set-up:** a "Servo gate" step after Motors that asks whether a gate is fitted. "No" skips it. "Yes" turns Fitted on and runs the same walk.
- **The numbers stay** in Settings › Servo gate as they are (screen and web), for a person who already knows theirs.
- Refused while a job runs. Today the gate's settings are refused only during a throw (`SETTINGS_REFUSED_IN_THROW`), but a walk that moves the gate does not belong in a purge either.

**Gate 2: the build.** The walk on the screen and on the web, from one table, as gate 1 settles it. The gate gets a move of one shutter, in its own module, behind the gate's interface (`gate.h`). The move queue is fixed so that no write ends a mode's wait on a move it did not ask for.

## How the unit shows it works

- On the ESP32 in the Pico 2 W's controller, which has the gate fitted, the owner's word first: the gate set up from the set-up and again from Settings, on the screen and on the web; each shutter at its own ends, the other still; Back stores nothing; the ends kept across a restart; a simulated charge with the gate, `charge_cycle` passing, the gate closing at the coarse stop as set.
- `menu_tour` with the new pages saved into the baselines, `reach` passing, `settings_roundtrip` and `api_check` passing.
- One unit is enough for the walk (application layer). The one-shutter move is a call of `chip_servo.h` that exists on both chips (`chip_servo_set` takes both widths), so it is proven on the ESP32, and on a Pico only at the owner's word.

## To settle with the owner

1. Whether this ADR comes before or after ADR-019.
2. Whether the set-up offers the gate (the owner's "perhaps").
3. Whether the unit leaves a margin at each end, or keeps the end where the person put it (proposed).

## Not in this ADR

- How the charge uses the gate (`coarse_stop_gate_ratio`, the order of close and precharge): the charge's, unchanged.
- Cutting the pulse when the gate is at rest: handed here by ADR-019 (the owner asked "Perhaps the servo gate can be turned off?" while the unit is idle), to be weighed with a gate fitted: an unpowered shutter can be knocked, and the first pulse then snaps it back. Not built in this ADR's gates as proposed.
