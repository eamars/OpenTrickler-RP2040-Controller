# ADR-020: the servo gate set up by watching it

Status: **Built** 2026-12-04, gates 2 to 6 built and proven at the bench, on the Pico W and the ESP32 ([progress](progress.md)), no servo moved. Closed at the owner's word the same day ("I need you to assume the code is good, and make sure the code base is production ready"): the test of a real gate is the owner's, on the ESP32, at the PR's review ([sign_off.md](sign_off.md)); what it finds is fixed in this ADR's PR. Merged by #161; the owner's test of the real gate passed that evening, with no finding ("I have tested the servo gate calibration function and I'm happy with the change"). Gate 6 the actions' choices in one format, D3 measured and reduced to it at the owner's word; gate 5 the pulse let go after each move outside a job, and the plugs' check, with no servo moved; gate 4 the walk, on the screen, the API, the web and the set-up, proven at the bench with no servo moved (the Pico W has none; the owner's test of a real gate to come); gate 2 the page's script minified (the Pico W's image 12.6 KB smaller); gate 3 one description of a job, the calibration on it, its screens the same before and after (the image 4.8 KB larger, not the break-even the design expected). The last gates: the last gates reordered by the owner the same day ("The order of the last gates, changed", below). Gate 3's design approved by the owner ("Approve"; "Gate 3's design", below). The order of the gates around seven fixes of duplication approved by the owner ("Approve."; "Duplication and inconsistency found", below). Gate 1's mock-ups drawn ([progress](progress.md); "Gate 1's design, as drawn", below); the ends as the servo's position decided the same day; the plugs' check proposed ("The plugs the wrong way round", below), and taken; the life cycle mapped and four departures from it corrected ("One life cycle", below), the mocks and the stand-in reworked to it the same day (the owner: "Yes, rework them"); seven duplications and inconsistencies found in the code it touches, each with one fix, and the order of the gates proposed around them ("Duplication and inconsistency found", below). Approved 2026-12-04 (the owner: "Approve, but I won't build it tonight."); gate 1 started the same day (the owner: "Start ADR-020 gate 1, the mock-ups. I'm not around today, so I cannot visually test the servo gate. So I want you to keep your test and mockup without touching the hardware yet."). Written 2026-12-03 at the owner's ask ("Propose the servo gate calibration ADR"), from the gate that ADR-008 handed to ADR-009 and that ADR-009 left out ("The servo gate's tuning is not part of ADR-009"). Its first text is in git, `docs/developments_plans/ADR-009-controller_and_tuning/legacy/README.md`, "A gate: the servo gate tuned by eye". Revised 2026-12-04 with the owner's three requirements and four answers (below). Read in the code at `9b74d079` (main).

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
- 2026-12-04, on gate 1's mock-ups:
  - "I want to unify the unit, and showing the percentage in decimal is not user friendly." Then, to milliseconds: "ms is still too technical heavy. I'd prefer "opening percentage, and closing percentage"." To the servo's position, 0 to 100 % of its travel: "Yes. That reads better. And I want a conversion happens at interface layer, and do not change the EEPROM data representation."
  - "Then I want you to consider what if the user installed the gates to the wrong port, similar to the motor direction and screen direction, I want you to support both, and allow the user to quickly identify the problem without damaging the hardware, as the servo gate can stuck in a position in the worse case scenario."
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
- **The numbers stay** in Settings › Servo gate (screen and web), for a person who already knows theirs: as the servo's position since 2026-12-04 (gate 1's design, below).
- Refused while a job runs. Today the gate's settings are refused only during a throw (`SETTINGS_REFUSED_IN_THROW`), but a walk that moves the gate does not belong in a purge either.

**Gate 1's design, as drawn** (2026-12-04, for the owner's word; the sheets in `mockups/`, the web on the stand-in, nothing on a unit). Where it settles what the bullets above left open, or differs from them:
- **The walk is a job,** as the calibration is: one at a time on the unit, refused while another job runs, its steps shown on the 12864 and in a sheet on the web wherever it was started, and driven from either (the knob or the page).
- **The servos let go first:** the first dialog sends both pulses 0 wide, so the shutters can be set half open by hand even on a gate that has moved since the start (until gate 6, its pulse holds). Cancel there leaves, nothing moved. Continue sends the first pulse, each shutter at the middle of its own stored ends.
- **An end is the servo's position, 0 to 100 % of its travel,** everywhere a person or a client sees it: the walk, Settings › Servo gate on the screen and the web, the console and the API (the owner, 2026-12-04, above). 0 % is the shortest pulse the unit sends (0.40 ms), 100 % the longest (2.60 ms): the unit's own range, so nothing is assumed of the servo (its degrees per ms differ by make), and that range is fixed for good as the meaning of 0 and 100 %. Shown to a tenth ("63.6%"). The defaults read: shutter 0 closed 63.6 %, open 27.3 %; shutter 1 the other way round.
  - **The EEPROM keeps what it keeps:** each end the same float, a share of the 20 ms period (`shutter0_close_duty_cycle`...), the record unchanged. The conversion is the interface's: the settings' table gives each end's field a conversion (position = (share - 0.02) / 0.11 x 100, and back on a write), so the GET, the PATCH, the export, the schema, the screen's row and the console's `setting` all give and take the position, and the gate's driver still reads the share.
  - **Its name says what it is:** the API's field becomes `shutter0_close_position` (and the other three), unit "% of the servo's travel", 0 to 100; a name `..._duty` holding a position would mislead a client. A copy of the settings made before (the v2.0 beta's `shutter0_close_duty`, v1's `/rest/servo_gate_config`) is converted by the web page's restore, as v1's files already are (`unit.js`); written to the unit as it is, its old names are ignored and said so (`ignored`).
  - **Under a heading of its own,** "Servo position", on the web: the gate's control above it shows another percentage, how open the gate is, and the two must not be read as one. The 12864's Shutters row says Open or Closed, no percentage.
- **The step: 0.5 % a detent,** 11 us, about a degree on a common hobby servo (0.5 to 2.4 ms for 180 degrees); a whole percent (22 us, some 2 degrees) is too coarse for "until it just closes". Both chips' PWM resolve finer than 1.3 us. The ADR's "in µs" above is read as this.
- **Nothing snaps, on either screen:** the moving shutter follows what is asked at 25 % a second at most (0.55 ms a second, some 50 degrees): a detent faster than that is dropped, as at the cup's fill, and a slider dragged across the web's whole range moves the shutter there in some 4 s, never at once.
- **The slider on the 12864** is the cup's fill's screen (first drawn with a bar under the figure, dropped: "One life cycle", below): the title names the end and leads back ("< Shutter 0 closed"), the figure the position ("63.0 %"), the line under it what to do ("Turn until it just closes", "Turn until fully open"), the click Keep. Each end starts where its shutter is: the first two at shutter 0's middle and then its closed end, the next two at shutter 1's middle and then its closed end.
- **The speeds on the 12864** are a control of three rows (Try it, with "2 of 3" while it runs; Closing speed; Opening speed, each "3.0/s", 0.5 a detent, set in its row) and the softkeys Cancel and Save; no line, as three rows fill the room. The try runs once as the step opens, and again from its row; the gate rests 0.5 s at each end so each move is seen.
- **Back, Cancel or Esc after the first pulse** asks "Discard what you set?", Cancel focused (the calibration's rule): nothing is stored, and **the servos are let go where they are,** not driven back to the stored ends: those may be the wrong plugs' (below), and going back to them could drive a shutter into its stop. The gate's next move ramps from where the walk left each shutter (gate 3's "the pulse the gate last held").
- **Where it starts:** Settings › Servo gate, a row "Set up" under Fitted, shown while Fitted is on; on the web, "Set up by watching" over the gate's control, locked until Fitted is on and unlocked the moment it is. In the set-up, step 4 of 5 where the unit carries a gate (4 steps where it does not), built as the scale's step ("One life cycle", below). The 12864 says "Is a servo gate fitted? Answer on your phone." and then shows the walk's own screens.
- **The API, proposed** (the stand-in plays it, `tests/gate_walk_mock.py`): `GET /api/v1/gate/walk` (the step, the end, each shutter's pulse, the ends found, the speeds, a try's round); `POST .../start`, `.../answer` (`continue`, `keep`, `save`), `.../move` (`{"to"}` or `{"steps"}`), `.../try`, `.../stop`. Positions as the settings give them, 0 to 100 %. The ends and the speeds are `settings/gate`'s own (the next section), so the walk's reply has none of them.
- **The web's budget:** the walk adds 4.2 KB gzipped, the page 49.75 KB of ADR-008's "about 50 KB" (45.5 KB on main), with the calibration's job code now shared. The build keeps the scripts' comments (`web_build.py` minifies the CSS alone): much of the page's growth is the walk's comments, and the plugs' check (below) would add to it. Room is the next web change's question: minifying the script is the obvious first remedy, a change to the build of its own.

**One life cycle: the settings, and the walk that sets them** (2026-12-04, the owner's check of the design: "A setup wizard should include the configurable settings, while the setup wizard should be considered optional, and the user may opt that out during the initial configuration ... make sure the life cycle and end-to-end user interactions are mapped, and consistent throughout the code base ... it should reuse the existing widgets and code."). Checked against what gate 1 drew; four places where it did not hold, each corrected here, for the owner's word before the mocks are redrawn:

- **The settings are the one record.** `settings/gate`: Fitted, the four ends (as the servo's position), the two speeds. Their life cycle is every resource's: defaults on a new unit (Fitted off; written silently into a blank slot), a write live, stored or put back (`save`, `revert`; the screen stores each row as it is set, `settings_write_and_save`; the web shows "Changed, not stored"), copied and restored, reset by a factory reset, read across an update by the migration, refused during a throw.
- **The walk is an optional way to set those same fields, by watching.** It holds no copy of its own. *Drawn:* the walk kept its ends and speeds in the job and wrote them at Save, with an API of its own for the speeds (`PATCH /api/v1/gate/walk`): a second life cycle beside the settings'. *Corrected:* each Keep writes that end into `settings/gate`, live; the speeds page is the settings' own two rows (the 12864's `ROW_STEP`, the web form's fields); the try is the gate's own Open and Close at those speeds; Save is the resource's save; Discard, Back, Cancel and Esc put back what the walk wrote, as it found it at its start, and the servos let go. Not the resource's revert: that would also put back a Fitted turned on and not yet stored (the web's form writes live), and so turn the gate off under the person who had just turned it on. The walk's API keeps only what is the walk's: start, answer (`continue`, `keep`, `save`), move, try, stop.
- **Optional, and opted out of at the set-up as any step is.** *Drawn:* the set-up's gate step offered "Yes: set it up" or "No servo gate", a skip that also said no gate was fitted; and once Fitted and `saved` it said "Its ends and speeds: Stored", Ready "Set up", though `saved` is just as true of the defaults on a new unit (a claim the unit cannot back). *Corrected,* as the scale's step is built: the step shows the gate's Fitted switch, the setting's own control written and stored at once (as the scale's make); "Set up by watching" under it, offered while Fitted is on; Next and "Skip this step", which leave the gate as stored. Ready says "Servo gate: Fitted" or "Not fitted", nothing it cannot know. The whole set-up stays skippable, as now.
- **The same code as the calibration's, not a copy.** *Drawn:* `gate.js` copied the calibration's sheet (`calibrationSheet`), its buttons, its way out and its poll. *Corrected:* one sheet for the unit's one job (a calibration and a walk never run together), and one loop that follows a job (read, draw a step once, change its figures in place, poll 250 ms running and 2 s idle), each used by both; the calibration's then proven unchanged on the stand-in.

| Where | What the person does | What it is, reused |
|---|---|---|
| Settings › Servo gate (12864) | Fitted; Set up; Check plugs; Shutters; the four ends; the two speeds | a list page with its toggle, action and step rows, as now. The end rows stepped by 0.5 %, moving only that shutter (gate 5's one-shutter move, the walk's), not the whole gate as `gate_show_end` does now |
| Settings › Servo gate (web) | Fitted, the ends, the speeds in the form; Set up by watching; Check plugs; How open, Open, Close | the settings' form from the schema, the gate's control, as now; the walk's start a button in a fields card, as the calibration's |
| The set-up, its gate step (web; the 12864 says "Answer on your phone") | Fitted; Set up by watching (optional); Next; Skip this step | the set-up's frame, the setting's control, `nextButton`, `skipButton`, as the scale's step; the 12864 the set-up's message page |
| The walk, first (both) | Set the gate half open by hand; Continue or Cancel | a dialog (12864); the job sheet's step (web) |
| The walk, an end (both) | Turn or drag until it just closes or is fully open; Keep; Back | a job whose turn acts, the cup's fill's, its figure the position in % with no bar (the figure is the reading; the bar drawn first was a new element); on the web the job's figure and a range input between − and + |
| The walk, the speeds (both) | Try it; Closing speed; Opening speed; Save or Cancel | a control page whose speed rows are the settings' own; the web's speeds the form's fields in the sheet |
| Discard (both) | Discard what you set? Cancel or Discard | the confirmation dialog as the calibration's (`confirmAction`; the 12864's dialog with Cancel focused) |
| Check plugs (both) | Set by hand; watch; Which way?; Swap, Set up, or Done | a dialog, a job's message with Stop, a list, dialogs: kinds that exist. Swap writes the four ends live, stored as that place stores |

What is new, all of it: on the web one widget, the range input (requirement 2's slider); in the firmware the move of one shutter (gate 5) and the walk's job. Every screen and page above is a kind, a part or a function that exists.

**Each way in, and each way out:**
- *In:* Settings › Servo gate (Set up, Check plugs), the set-up's gate step, the API (`POST /api/v1/gate/walk/start`). Refused, and said why, where the build carries no gate (none of these exist), while Fitted is off, and while a job runs (a charge, a purge, a calibration, an update, the other one of these two).
- *Out:* Save (stored); Discard, Back, Cancel or Esc (reverted, the servos let go); stopped by another client or at the unit (the same); a restart or a power cut (the live writes gone with the RAM, as any setting not stored; the servos limp from power-on). The page left mid-walk: the job runs on, on the 12864, and the sheet opens again on any page that reads it, as the calibration's.
- *Meanwhile:* the gate's own moves (Open, Close, a charge) are refused while the walk runs: it is the unit's job, and a calibration is refused, as the walk is while one runs. A write to `settings/gate` is not refused: the walk's own speeds are such writes, and another client's write is seen as any live write is ("Changed, not stored").

**The plugs the wrong way round** (proposed 2026-12-04, for the owner's word; the 12864's screens on `mockups/gate_check_12864.png`, the web not yet drawn). A person may plug shutter 0's servo into shutter 1's output: at the set-up, or later, after the gate was off for cleaning.
- **What happens:** the servos move with their shutters, so each output then drives the other shutter with this one's ends. The shutters are mounted mirrored, so each goes the other way: the gate opens when told to close, and a throw's powder waits on a closed gate and falls at once when it "closes". An end found for one shutter can also lie past the other's stop: that servo then pushes against it, at its stall current, for as long as its pulse lasts. The unit cannot tell: it has no feedback from a servo. Only the person sees it.
- **Both ways are supported already, by the ends:** each output's two ends say which way its shutter goes (`_servo_gate_set_current_state` takes either order). The walk finds them by watching whatever moves, so a gate set up by the walk is right whichever way it is plugged. No setting of a direction is needed, as the motors' and the screen's are: the ends hold that fact, and a second place for it could disagree with them.
- **A swap put right in one step, "Swap":** the two shutters' stored ends exchanged (shutter 0's two to shutter 1, and shutter 1's to shutter 0), stored at once. That is exactly what a swapped plug needs, the servos and their mounting unchanged, and it writes only the four fields there are: nothing is added to the record. Against a stored switch ("Plugs swapped", as the motors' direction): a field appended to the gate's record, read by every move, and a walk's ends found with it on belonging to the other output when it is turned off. Recommended: the swap of the ends.
- **Found in a few seconds, touching no stop: "Check plugs"** (Settings › Servo gate, a row under Set up on the screen, a button beside "Set up by watching" on the web; and offered at the set-up's gate step once its ends are stored):
  1. the servos let go, the gate set half open by hand, Continue: the walk's first two screens;
  2. both shutters moved slowly (the walk's 25 % a second) from the middle a quarter of the way toward their closed ends, never near an end, so neither way round can reach a stop; then the servos let go;
  3. "Which way?": Both closed (the plugs match the ends stored: nothing changes), Both opened (the plugs are swapped: Swap, then the check again), Not both the same (one shutter's ends do not match its output, or a servo did not move: set it up by watching, which finds all four);
  4. Stop, Back or Cancel at any moment lets the servos go.
- **No stall outlasts its move, outside a job** (gate 6, proposed in place of the cut at idle): a pulse is held while a job runs (the charge needs its gate held against the motors' shaking) and while a move or the walk runs; otherwise the servos are let go once a move has had its time (its travel at the gate's speed, and 0.5 s). The cut at idle, as approved, holds a servo stalled by a wrong end for the attended time, 5 minutes by default (ADR-019's `dim_after_minutes`); this one for the move alone. A gate pressed Open or Close at the unit is then limp a moment after, held by its gears where it stopped, and its next move ramps from there. The owner's "The servo should not bear any load in idle" is kept, and widened to "only while it moves or a job needs it".

**Duplication and inconsistency found, and one fix for each** (2026-12-04, at the owner's word: "If you see the inconsistency, or potential duplication you are permitted to call that out, and include in this ADR for a unified fix. Ultimately this should save more flash space by reusing exisiting components and widgets."). Read in the code this ADR touches; measured on the Pico W's image of 2026-12-04 (ADR-021's build: 952.5 KB of its 1,016 KB slot, 63.5 KB left), by `size_report.py`, the symbols (`arm-none-eabi-nm -S`) and the portal as built. Each figure below is an estimate until built and measured.

| # | What | Where, measured | The fix | Flash it saves |
|---|---|---|---|---|
| D1 | The portal's script is served with all its comments and indent: the build minifies the CSS alone (`web_build.py`, `minify_css`) | the script 155.8 KB of the page's 187 KB; the page 49.75 KB gzipped on this branch, of ADR-008's "about 50 KB" | the script built as the CSS is: comments and leading space out. Nothing the page does changes | some 14.6 KB gzipped on both boards (the page 35.1 KB, measured by taking them out of this branch's page) |
| D2 | Each job is written by hand twice: its screens and keys in the menu (`screen_calibration`, `calibration_key`, `calibration_result_lines`..., `cleanup_key`, `screen_job`), and its API (`write_calibration`, a handler for each answer, each body read by hand). The walk and the plugs' check would be two more of each | the calibration's alone: some 4 KB in the menu, 4 KB in the API's code, besides its schema text | **one description of a job**, kept by its module: its steps, each a kind of screen the menu has (a dialog, a job whose turn acts, a control, a message), its words, its softkeys and the answer each gives, what its turn does, its figure; a step's own drawing only where a table cannot say it (the calibration's result). The menu draws and drives any job from it; the API's GET gives its step and the answers it takes, and one `POST .../answer` checks an answer against the step. The calibration moved onto it first, proven unchanged; the walk and the check built on it | the walk and the check cost tables and words, not code: some 6 to 10 KB not added; the calibration's own code smaller once moved, measured then |
| D3 | The API describes its actions, the states and the events in JSON written by hand, while the settings' schema is made from their tables; and each action's body is checked by its own code, a setting's by the table | 19.1 KB of JSON in `api_v1_commands.c`'s strings, 7.2 KB of it key names and punctuation (661 keys) | each action described in a table as a setting is (its path, method, fields as `setting_field_t`, refused while, about), its schema written by the settings' own writer, its body checked by the same code as a settings write. The walk's and the check's actions are rows | some 3 to 5 KB (the key names and punctuation, less the tables' own size); each new action a row. **Measured at gate 6: not so, and not built**; only the choices' one format ("Gate 6's design") |
| D4 | A job started elsewhere is found two ways on the web: the page's event stream and its job strip (`stream.js`, `watchJobs`), and each job view's own read every 2 s while idle (`followJob`, the calibration's and the walk's) | two requests a view every 2 s, to a unit whose web has little memory (AGENTS.md) | the job views follow the stream's state (the unit's job) and read their resource only while their job runs | a little code; the idle reads gone |
| D5 | The job strip on the other pages knows a charge, a purge and an update (`STRIP_JOBS`), not a calibration: one running shows nowhere off its own page, and the walk would not either | `update.js` | the strip from the same list of jobs as the menu's (D2): every job shown, with its own page and Stop | none; a gap closed |
| D6 | Each job's "Discard?" is a dialog page of its own in the menu (`page_calibration_discard`, its rows and act); the walk would add one | `menu_nav.c`, some 0.3 KB each | one dialog page, its words and its stop the job's (D2) | some 0.3 KB a job |
| D7 | The gate is moved four ways at the unit with two kinds of motion: the end rows in Settings move the whole gate to that end (`gate_show_end`), the walk one shutter | `menu_nav.c`; the API's `PATCH /api/v1/gate` and the cleanup's Gate move it whole, rightly | the end rows move only that shutter, by the walk's move (gate 5's one-shutter move): one way to set an end, wherever it is set | none; one motion |

**The order of the gates,** approved by the owner 2026-12-04 ("Approve.") and numbered so. Each fix goes in before the walk, so the walk is built on it and not moved onto it after:
- **Gate 2:** D1, the script built without its comments: a change to the build alone, proven by the stand-in's pages and the unit serving them. First, as it gives the room the rest is built in. Built: 12,898 bytes on both boards, from main's page (45,540 bytes gzipped, to 32,642); the estimate above was taken on gate 1's branch, whose page carries the walk.
- **Gate 3:** D2, D5 and D6: the job's description, the calibration moved onto it and proven unchanged (its pages in `menu_tour`'s baselines, `reach`, `api_check`, the calibration's simulation and the stand-in), the strip and the one discard dialog.
- ~~Gate 4: D3~~, ~~gate 5: the walk~~, ~~gate 6: the cut and the plugs' check~~: reordered 2026-12-04, below.

**The order of the last gates, changed** (2026-12-04, at the bench's day: the owner, "continue with the development, until the end of ADR, then I will run the bench test for servo gate test when I'm at home by the end of today"; asked whether D3 may wait, "Walk first, D3 after"). The walk is what tonight's test needs; D3 is a refactor of every action. Its cost: the walk's and the check's actions are written as today's are, and moved onto D3's tables in its gate (some six rows). Numbered in the order built:
- **Gate 4:** the walk (below) on all three, with D4 and D7.
- **Gate 5:** the pulse let go after each move (below; the owner took the proposal, "After each move"), and the plugs' check (the owner: "Build it").
- **Gate 6:** the actions' choices in one format, D3 reduced to it at the owner's word ("Gate 6's design", below).

**Gate 6's design** (D3; drafted 2026-12-04 after gate 5; approved the same day, the owner: "Build it whole"; then measured again before anything was built and **reduced to the choices' format**, the owner: "Fix the format only"; the last bullet below says why). Measured on the Pico W's schema (gate 5's image): 51 actions, 25 fields, 30 choices; their JSON 16,711 bytes as served, of which the `about`s are 9,273, the examples 281, the key names and punctuation 4,867. A field's table entry (`setting_field_t`) is 92 bytes.
- **Found: the actions' choices are in two formats.** Four give them as plain strings (the calibration's `part` and `answer`, the Wi-Fi join's `auth`, the set-up's `step`), three as every setting does, `{value}` objects (the factory reset's `confirm`, the walk's `part` and `answer`). `unit_api.py` reads only the objects, so its check of the other four's bodies cannot work.
- **An action is a row** (`settings_action_t`, beside the resource's table): its method, path, fields (`setting_field_t`, at their offsets in a struct of the action's body), `refused_while`, `kind`, `about`, example, and a check of its own for what a table cannot say. Five need one today: a charge's target by its decimal places, the purge's speed taken at the motors' most rather than refused, the walk's move by `to` or `steps` and not both, the Wi-Fi key's length by its security, the hello's printable ASCII.
- **The schema's actions and an action's usage** (a GET of its path) are written from the rows by the settings' own field writer: every action's choices in the one format of the settings, `{value}`; the keys that are a resource's alone (a field's `access`, its `refused_while`) not written for an action's field.
- **The body is checked by the settings' own code:** an unknown field 400 `unknown_field`, each field read by the code a settings write uses (`wrong_type`, `out_of_range`, `not_a_choice`), a required one missing refused, then the action's own check. The handler then reads its struct and keeps its refusals of state (`busy`, `not_now`, ...).
- **What a client sees change:** the four actions' choices become objects; a body's refusal is worded as a setting's (its code and field as now). `unit_api.py`, the stand-in and `api_check` follow; the assistant's guide names neither (read). The gate's rows are added where a gate is handed, as now.
- **The estimate:** the schema some 2.3 KB less (its words 10.1 KB, the tables 3.8 KB, the writer's loop 0.5 KB); the handlers' own checks 1 to 3 KB less at `-O0`: 3 to 5 KB, the ADR's figure, its lower end likelier. Each new action then a row.
- **Proven by:** `api_check` (every action called, each answer as api_v1.md says, each code in the schema's errors), `web_robust`, `settings_roundtrip`, the stand-in's pages, the schema read before and after; on the Pico W (the API is the application layer).
- **Measured again, before building: the saving is not there.** The figures above count all 51 actions, but 21 of them (the settings' saves and reverts) are written from the settings' tables already. The 30 written by hand are 12,760 bytes of JSON; as tables, their words stay (some 9.1 KB, their paths too: our code at `-O0` merges no strings) and the tables add 3.9 KB, so the schema would grow some 0.5 KB. The handlers that read a body are 7.1 KB with all they do, so moving their checks saves 1 to 2 KB at most, for every one of the 30 touched. The Pico W has 47 KB of flash free. What is kept is the defect found: the four actions' choices written as every other choice, `{value}`, as api_v1.md already says they are; `unit_api.py` and the stand-in check those bodies again. D3's tables are not built, in this ADR or another: two places for an action's description, which `api_check` holds together (every action called, each answer and code as the schema says), cost less than the refactor.
- **The other ways, and what each costs:** the schema alone from tables (some 2.3 KB, the choices in one format), each handler keeping its own check: the schema and the check stay two places, the duplication D3 was found for. Or D3 out of ADR-020 into an ADR of its own: ADR-020 closes after the owner's test of the gate, D3 waits.

This widens ADR-020 past the gate, as the owner asked: D1 to D3 touch the build, the calibration and every action of the API, each proven on its own before the next.

**Gate 3's design: one description of a job** (drafted 2026-12-04 at the owner's word, "Yes, draft it"; approved the same day with the web in the screen's words: "Approve"). Read in the code at `6096688e` (main).

*What is written more than once today:*
- **the calibration's steps, three times:**
  - `calibration.c`: the steps, and which answer each takes (`calibration_answer`'s table);
  - the menu: each step's title, lines and figure (`screen_calibration`), its keys (`calibration_answer_label`, `calibration_left_label`), what the knob and a click do (`calibration_key`);
  - the web: `jobCard` in `settings.js` says each step again, in other words. The screen's "Keep it as its capacity?" is the web's "Keep it as the cup's capacity? No pour of a calibration passes it."
- **the result's lines, twice**, labelled differently:
  - the menu (`calibration_result_lines`): "Fine tube", then Minimum, Was, A turn;
  - the web: "Fine minimum", Was, "Fine weight a turn".
- **the result's scroll:** `calibration_key` scrolls its notes by code of its own, beside the notes pages' own (`page_kind_key`), with a line count of its own (`CALIBRATION_NOTES_LINES`).
- **the discard dialog:** a page for one job (`page_calibration_discard`; D6).
- **the strip:** a list written by hand that knows two of the unit's jobs (`STRIP_JOBS`; D5).

*The description.* A job with steps is described once, in its own module, as a setting is: a table of its steps. That covers the calibration's three parts today, and the walk and the plugs' check next. Each step has:
- **its name**, the API's (`cup_on`, `fill`...), unchanged;
- **its kind**, one of four screens the 12864 already draws:
  - **ask**, a dialog: a title, up to three lines, a way out and an answer;
  - **wait**, a job's screen: a title, the figure and its unit, a line under it, a way out;
  - **adjust**, a job's screen whose turn acts: the fill's pour, the walk's move. Its click is its answer and Back its way out, the title's "<" (the fill's screen today);
  - **result**, notes ending in their button: Back asks the job's discard question;
- **its words**, title and lines as the 12864 shows them, with a value put in by the job where a line has one ("It holds %s");
- **its keys**: the way out (Cancel, Stop or none) and the answer, which is both the word on the key and the word the API takes;
- **a sentence for the web alone**, only where the screen's short lines leave something unsaid (the web's notes today), as a setting has its `about`.

A job then is:
- its name, which is its API's path (`/api/v1/<name>`);
- its word while it runs ("Calibrating");
- its discard question ("Discard what was found?", and the walk's "Discard what you set?");
- its flows, a list of its steps for each part:
  - the cup: `cup_on`, `zeroing`, `fill`, `keep`, `empty`;
  - the scale and a powder: `cup_on`, `zeroing`, `running`, `paused`, `result`, `failed`, with their own lines and keys where they differ (Start, not Next; Keep or Save).

What changes within a step comes from one function of the job, which fills a **view**: the step, its figure, its lines' values, and the result's lines (`calibration_result_lines`, moved from the menu into the calibration's module). The tables and the view's writer are in a source free of the chip and the RTOS, so the PC build takes them (below).

*Who reads it, and what each asks of it:*
- **The menu:** one screen function and one key function for every job with steps, in place of `screen_calibration` and `calibration_key`:
  - the view drawn as its kind's screen;
  - the knob moves between the keys (ask, wait), or goes to the job's turn (adjust), or scrolls the notes by the notes pages' own scroll (result);
  - a click does the focused key;
  - Back is the way out, or at a result the one discard dialog, in the job's words (D6).
- **The API:**
  - `GET /api/v1/calibration` keeps every field it has (api_v1.md) and adds `view`: the step as the screen shows it, in its words;
  - an answer is checked against the step's own keys by one function for every job, in place of `calibration_answer`'s table;
  - the paths stay (`answer`, `pour`, `save`, `stop`).
- **The web:**
  - one drawing of a step from `view`, in gate 1's shared job sheet (`showJobSheet`, `followJob`), in place of `jobCard`;
  - the adjust's key by the step's kind: the fill's Hold to dispense today, the walk's slider in gate 5.
- **The strip (D5):**
  - the index lists the unit's jobs (`jobs`: each one's name, word and path, given at its registration, `jobs_register`): the charge, the purge, an update and the calibration;
  - the strip draws from that list: a calibration started anywhere shows on every page, with Open (its sheet over the page) and Stop.
- **The console:** `screen` reads the same model as today; `calibrate ...` is unchanged.

*What stays as it is:*
- **the charge's and the cleanup's screens:** each is one screen with controls of its own (the chart, the speed row), not a run of steps. They join the list of jobs only, for the strip;
- **the calibration's method, its runs, its records and their saves** (`calibration.c`'s parts, `calibration_method.c`): only how its steps are said moves.

*What a person sees change:*
- **on the 12864:** nothing; proven picture for picture, below;
- **on the web:** the calibration's sheet says what the screen says. Its lines are the screen's, the web's sentence under them where it has one, and the result is in the screen's lines (a powder's: "Fine tube", then Minimum, Was, A turn). This is the one visible change, and it is for the owner's word.

*Flash:*
- **the calibration moved costs about what it saves.** Out: its menu code, some 2.4 KB (`screen_calibration` 1,148 bytes, `calibration_key` 744, the keys' labels, the discard page), and the web's `jobCard`. In: one screen and key function, the tables, and the view's writer. Measured when built.
- **the saving is the walk's and the check's:** their tables of steps and their words, with no screen, keys, answer check or web card of their own. Gate 1's stand-in walk alone is some 210 lines of `gate.js`, and its screens would have been a menu of their own.

*How it is shown to work:*
- **on the unit, at the bench:**
  - before the change, each part run to its end with `screen` read and `snap` taken at every step; the same after. The two the same, word for word and key for key, each picture the same;
  - `menu_tour --compare` and `reach` passing. The discard dialog's page takes a name of its own, not the calibration's (`calibration/discard` today): its picture is saved into both baselines under that name, the same picture;
  - `api_check` passing, the calibration's reply with every field as before and `view` added;
- **on the stand-in:** the calibration's sheet drawn from `view`, each step driven. Its mock (`tests/calibration_mock.py`) gives the view from the firmware's own tables through the PC build, as `tests/calibration_sim.py` takes its method, so the stand-in cannot say other words than the unit;
- **on the PC build:** the tables checked: each step of each flow named, each answer on its step's key alone.

**Gate 4: the walk built** (numbered 5 until 2026-12-04's reorder). As gate 1 settles it, on the screen and on the web, from one table. The ends' position is the settings' conversion (a field's own, for every interface), the fields renamed, the web's restore converting an earlier copy, api_v1.md and the assistant's guide (`agent_guide.md`) following; the baselines' Servo gate page saved again on both boards. The gate gets a move of one shutter, in its own module, behind the gate's interface (`gate.h`). The move queue is fixed so that no write ends a mode's wait on a move it did not ask for.

**Gate 5: the pulse let go after each move** (numbered 6 until the reorder; first "cut at idle", changed by the owner 2026-12-04 to the proposal in "The plugs the wrong way round": "After each move"). Outside a job, once a move has had its time, both pulses go to 0 width: the servos are limp and silent. While a job runs (a charge, the walk, the check) the pulse holds. *Superseded below in this paragraph:* when the unit is idle (ADR-019's state), both pulses go to 0 width. The next move first sends the pulse the gate last held, then moves from there, so a shutter left where it was does not move, and a knocked one goes back to where the gate thought it was. While a job runs or a person is at the unit, the pulse holds.

## How the unit shows it works

- On the ESP32 in the Pico 2 W's controller, which has the gate fitted, the owner's word first, and only small moves until the owner says the gate's ends are known:
  - the gate set up from the set-up and again from Settings, on the screen and on the web;
  - the first pulse at half open, a gate set half open by hand not moving;
  - each shutter at its own ends, the other still; Back stores nothing; the ends kept across a restart;
  - a simulated charge with the gate: `charge_cycle` passing, the gate closing at the coarse stop as set.
- Half a second after a move outside a job, both pulses 0 wide ("Servo gate: pulses off, the servos let go" on the console), the servos silent (the owner's ear); held through a job; the next move with the shutters left alone moves nothing.
- The plugs' check on the real gate: Both closed as it is plugged; with the two plugs exchanged, Both opened, Swap, and the check again Both closed.
- `menu_tour` with the new pages saved into the baselines, `reach` passing, `settings_roundtrip` and `api_check` passing.
- One unit is enough for the walk (application layer). The one-shutter move and the cut are calls of `chip_servo.h` that exist on both chips (`chip_servo_set` takes both widths), so they are proven on the ESP32, and on a Pico only at the owner's word.

## Not in this ADR

- How the charge uses the gate (`coarse_stop_gate_ratio`, the order of close and precharge): the charge's, unchanged.
