# ADR-020: progress

## Gate 1, 2026-12-04: the mock-ups, for the owner's word

Started at the owner's word: "Start ADR-020 gate 1, the mock-ups. I'm not around today, so I cannot visually test the servo gate. So I want you to keep your test and mockup without touching the hardware yet." Nothing touched a unit. Branch `adr020_gate1`. The design drawn is in the README, "Gate 1's design, as drawn".

**The 12864:** `tools/ui_mock/gate_12864.py` draws the walk's 14 screens in the menu's faces and grid onto `mockups/gate_12864.png` (each alone in `mockups/gate_screens/`): Settings › Servo gate with its Set up row, the dialog that lets the servos go, the four ends on their sliders, the speeds tried and saved, the discard's question, and the set-up's step. Every text checked for its width by the script; looked at against `embedded-ui-design`: the first dialog named its Continue key ("by hand, then Continue"), changed to "by hand first", as the screen teaches no controls; the set-up's step drawn as a two-line message with the hotspot's mark, as the set-up's screens are.

**The web, on the stand-in** (`tests/web_test.py`, the real pages): the walk is `src/web/api/portal/gate.js`, in the calibration's wizard sheet; its start in Settings › Servo gate (`settings.js`) and the set-up's step after Motors (`setup.js`); its API played by `tests/gate_walk_mock.py`. Driven by hand in the agent's browser at 390 x 664, and at 1280 x 800 in the dark theme, no error in the console:
- the start locked while the gate is not fitted, unlocked the moment Fitted is turned on (it was unlocked at first: the walk's own drawing set the button from "running" alone; fixed);
- the first pulse at the middle of the stand-in's stored ends (0.64 and 1.80 ms: 1.22);
- a drag to the range's end followed at 0.5 ms a second (2.19 after about a second, 2.60 some 3 s from 1.24), never at once; - and + a step each;
- each end started where its shutter was; shutter 1 at its own middle;
- the speeds step tried at once ("Opening and closing: 1 of 3"), then "Change a speed, then try it again";
- Save stored the four ends and the speeds (`saved: true`); the page then still said "Changed, not stored": it did not read the settings again after the walk; fixed (the walk's end redraws the page);
- Cancel and Esc after the first pulse asked "Discard the ends you set?", Cancel focused; Discard ended the walk with nothing stored;
- the set-up's step 4 of 5: Yes, the walk, Save, then "Its ends and speeds: Stored" (first "Servo gate: Set up" under the heading "Servo gate", said twice: changed); Ready lists "Servo gate: Set up".

The screenshots are on one sheet, `mockups/gate_web.png`. The page is 49,224 bytes gzipped, 45,540 on main.

**Left for gate 1:** the owner's word on the two sheets, and on the one difference left as it is (the ends in ms in the walk, as a share of the period in Settings).

## Gate 1, 2026-12-04, later: the ends as the servo's position; the plugs' check proposed

The owner on the first sheets: the share of the period ("0.090") is not friendly, ms "still too technical heavy"; the servo's position, 0 to 100 % of its travel, "reads better", converted at the interface and the EEPROM's data unchanged. Then: consider the gates plugged into the wrong ports, support both, and let the person find it quickly without damage. The design is in the README (gate 1's design; "The plugs the wrong way round").

**Redrawn:**
- the 12864's sheet (`gate_12864.py`): each end's figure in % ("63.0 %"), the bar the same, 0.5 % a detent; Settings › Servo gate's row "Shutter 0 closed 63.6%" fits its row;
- the stand-in (`gate_walk_mock.py`'s `position_interface()`): the recording's gate settings and schema as gate 2's unit is to give them, `shutter0_close_position`..., "% of the servo's travel", 0 to 100, under "Servo position"; the walk's API in positions (`positions`, `target`, `ends`, `detent`, `min`, `max`, `move {"to"}`);
- the web (`gate.js`): the figure in %, at the weight's size (at the calibration's three-character size "100.0" ran past a phone's width, its "%" off the screen: seen at 390 px, fixed); the walk's reply first named its slider's step `step`, which the walk's own `step` overwrote and the sheet drew empty (seen, renamed `detent`);
- Discard lets the servos go where they are, not back to the stored ends: with the plugs the wrong way round those could drive a shutter into its stop.

**Checked on the stand-in** (390 x 664 light, 1280 x 800 dark): Settings › Servo gate's ends in % under "Servo position"; the walk's first pulse at the middle of the stored ends (10.9 and 63.6: 37.2); a drag to 100 at 61.8 after about a second, 100.0 after 3 s; - three times from 100 to 98.5; Keep four times, each end starting where its shutter was; Save storing the four positions. The web sheet `gate_web.png` taken again (the Settings form in %, an end at 62.5, the computer's dark view); the page 49,302 bytes gzipped.

**Proposed, not built:** the plugs' check's seven screens on the 12864 (`mockups/gate_check_12864.png`); its web, once the owner has chosen.

## Gate 1, 2026-12-04, later still: the life cycle mapped, the mocks reworked to it

The owner asked whether the walk is an optional wizard that sets the configurable settings, with the life cycle and every way in and out mapped and consistent, reusing the existing widgets and code. Read against the set-up's and the calibration's code, it was not, in four places (the README, "One life cycle"); the owner: "Yes, rework them".

**Reworked:**
- **The walk holds nothing of its own** (`tests/gate_walk_mock.py`): each Keep writes the end into `settings/gate`, live, through the stand-in's own settings write; the speeds are the settings' own fields; `answer save` is the settings' own save (the stand-in's save path); stop puts back what the walk found at its start, live. Its `PATCH /api/v1/gate/walk` and the `fitted` of its start are gone. The gate's moves and a calibration are refused while it runs, and it while a calibration runs.
- **One job sheet and one job poll** (`settings.js`): `jobSheet`, `showJobSheet` and `hideJobSheet` (each job closes only its own sheet), `liveInto`, `followJob` and `stopJobPoll`, `jobButton` and `jobOut`, taken out of the calibration's code; the calibration and the walk both use them. `gate.js` lost its copy of each.
- **The speeds in the walk are the settings form's own fields** (`control`, `limitsOf`, `fieldId`, in the form's `.form` and `.fields`), the stepper drawn for them gone.
- **The set-up's gate step is built as the scale's:** Fitted, the setting's control, written and stored at once; "Set up by watching", optional, offered while Fitted is on; Next and "Skip this step". Ready says Fitted or Not fitted.
- **The 12864:** an end is the cup's fill's screen exactly (no bar); the speeds page the cleanup's control, its rows drawn by `parity_12864.rows` (a row being set as the menu draws it); the ends shown in Settings' rows in %; Discard asks "Discard what you set?" (it puts back the speeds too).

**Checked on the stand-in,** the pane shown (hidden, the browser held back the confirmation's close event, and Discard looked broken: `confirmAction`, unchanged code, resolved once the pane was shown):
- the calibration as before on the shared sheet: the cup's part from Settings (its steps, the fill, Cancel closing the sheet) and a powder's from its page;
- the walk: locked until Fitted; each Keep written live (`saved: false`); a speed written live from the sheet's field; Save storing all (`saved: true`); Discard after a Keep putting back the end as found (`saved: true` again); a gate move refused while it ran (409);
- one job at a time: a calibration refused while the walk ran, the walk while a calibration ran;
- the set-up on a unit never set up (`--hotspot`): step 4 of 5, Fitted stored at once, the walk from it, back on the step after Save, Ready "Servo gate: Fitted"; laid out as the scale's step;
- no script error in either tab's console.

The web sheet `gate_web.png` taken again with the new set-up step, Ready, the speeds and the discard question. The page 49,750 bytes gzipped.

## 2026-12-04: duplication and inconsistency, surveyed

At the owner's word: "If you see the inconsistency, or potential duplication you are permitted to call that out, and include in this ADR for a unified fix. Ultimately this should save more flash space by reusing exisiting components and widgets." Read in the code ADR-020 touches; measured, nothing changed:
- the Pico W's image (`build_w`, ADR-021's build of 2026-12-04) by `size_report.py`: 952.5 KB of 1,016 KB; ours 413.7 KB, the API 117.6 KB, the menu 47.5 KB, the web pages 44.8 KB;
- the symbols by `arm-none-eabi-nm -S`: the calibration's menu code some 4 KB (`calibration_result_lines` 1,488 bytes, `screen_calibration` 1,148, `calibration_key` 744...), its API code some 4 KB (`write_calibration` 2,216, `api_v1_calibration_start` 596...);
- the API's hand-written JSON: 19,060 bytes in `api_v1_commands.c`'s strings, 7,196 of them key names and punctuation (661 keys);
- the portal as built on this branch: its script 155,842 bytes; with its comments and leading space taken out, the page 35,142 bytes gzipped against 49,750 (a script that cuts whole comment lines and trailing comments after two spaces; an estimate of what the build would do).

Seven findings, D1 to D7, each with its fix and what it saves, are in the README with the order of the gates they ask for, for the owner's word.

## 2026-12-04: the order approved; gate 1's plan on main

The owner: "Approve." (the order of the gates, README). Gate 1's plan, the README, this file, the index's row, the mock-ups and their tool (`tools/ui_mock/gate_12864.py`), went to main as a change to the plans alone. The stand-in's walk (`src/web/api/portal/gate.js`, the shared job pieces in `settings.js`, the set-up's step in `setup.js`, `tests/gate_walk_mock.py` and its wiring in `tests/web_test.py`) stays on branch `adr020_gate1`, unmerged: in the portal it would go into the image. Gates 3 and 5 take it up from there, each piece on the code its gate leaves.

## Gate 2, 2026-12-04: the portal's script built without its comments (D1)

Branch `adr020_gate2`, from main. Nothing touched a unit (the owner's word of the day).

**Built:** `scripts/web_build.py`'s `minify_js`, run on the joined script as `minify_css` is on the stylesheet. It reads the script once and leaves out its comments, each line's indent, trailing space and empty lines. Every string, template literal (its `${...}` read as code) and regular expression is copied as it is, and every line's end in code is kept, so no statement the language ends at a line changes. No name is shortened: the page still reads as its source, less its comments. Only the Python standard library, as before.

**Measured:**
- the script 155,842 bytes to 89,841 (24,679 gzipped); the page 171,419 bytes to 120,782; gzipped, as the unit serves it, 45,540 to 32,642: 12,898 bytes;
- the Pico W's image 952.5 KB to 939.9 KB of its 1,016 KB slot (76.1 KB left); the Pico 2 W's 926.0 KB of 1,792 KB. Both built by their scripts, no error.

**Checked:**
- `node --check` on the script before and after: both parse;
- each line of the built script is a line of the source, trimmed, less only a comment at its end, and no line of code is left out (a checker read both line by line: none differ);
- the page as served holds no comment; its `https` addresses the same set as before;
- on the stand-in (`tests/web_test.py`), the same actions on the minified page and on main's, each judged by what the stand-in held after it: a charge setting written (`saved: false`), Store (`saved: true`), the cup's calibration started (`running`, its sheet open) and cancelled (`idle`), the Unit page's facts; the two the same, no script error. On the minified page a charge with a target: the cup's question, then `charging`, Stop, `idle`. Every page opens by its address.

**At the bench, 2026-12-04** (the owner: "Bench is ready"): the gate's image on the Pico W (939.9 KB) and on the ESP32-S3-Pico, each flashed and serving the page, 32,693 and 32,642 bytes gzipped (the version's words differ). Opened from each unit: the Trickler, the Loads, the Powders, the Settings and a settings form (Charge), the Unit; a charge started from the page on the simulated scale (its cup question answered), poured, and stopped from the page. No script error on either. Each unit's settings compared with a copy taken before: the same.

## 2026-12-04: gate 3's design drafted

At the owner's word: "Yes, draft it". Read in the code at `6096688e`, nothing changed, no unit. The calibration's steps are said in three places: `calibration.c` (which answer each step takes), the menu (`screen_calibration`, `calibration_answer_label`, `calibration_left_label`, `calibration_key`) and the web (`jobCard`), the web in words of its own; its result's lines twice, labelled differently; its result's scroll by code of its own beside the notes pages'. `GET /api/v1/calibration` is described in api_v1.md and not in the assistant's guide. The design is in the README, "Gate 3's design": a job's steps as a table in its module, four kinds of step the 12864 already draws, one view that the menu, the API (`view`, every field kept) and the web read, the jobs' list for the strip, one discard dialog. The one visible change, the web's calibration in the screen's words, is for the owner's word.

Approved by the owner the same day: "Approve", the web's calibration in the screen's words with it. Built on `adr020_gate3`, from main.

## Gate 3, 2026-12-04: one description of a job, the calibration on it (D2, D5, D6)

Branch `adr020_gate3`, from main. Nothing touched a unit (the owner's word of the day). Built as the design says, with three departures, each below.

**Built:**
- `services/job_steps`: a step's kind (ask, wait, adjust, result), its words as the 12864 shows them, its way out and its answer; a job's flows of steps; the view a job fills; every job registered by `jobs_register`, with steps or not.
- The calibration's three parts as tables (`calibration_steps.c`); `calibration_view()` fills the step now, the result's lines moved from the menu into it; the answer checked against the step's own key (`calibration_job_answer`), its table in `calibration_answer` gone.
- The menu: `screen_steps` and `steps_key` for any job with steps, in place of `screen_calibration`, `calibration_key` and their labels; the result scrolls by the notes pages' own code (`notes_key`, taken out of `page_kind_key`); one discard dialog (`discard`), its title and question the running job's (D6). One weight's text for the menu and a job's view (`charge_mode_weight_text`).
- The API: `GET /api/v1/calibration/view`, the step in the screen's words; `answer` takes `save` at the result; the index lists the unit's jobs (`jobs`).
- The web: a step drawn from the view in the job's sheet (`stepCard`, `followSteps`), in place of `jobCard`; gate 1's shared sheet and poll taken in; the strip from the index's jobs, a job with steps opening its sheet over any page (D5).

**Departures from the design:**
- **The view is a path of its own,** not a field of the calibration's reply: with it, a powder's result came to some 1,790 bytes, past a reply's 1,536 (`HTTP_SERVER_REPLY_MAX`). The web reads the view every half second while a part runs and the calibration every 2 s for its cards.
- **The result's title is reached by the knob:** the notes pages' scroll focuses the title when turned up past the top, and a click there asks the discard question. The calibration's own scroll did not; the picture at rest is the same.
- **The flash:** the design said "about what it saves". Measured, the Pico W's image is 957.3 KB, 4.8 KB more than main's 952.5 (the page 199 bytes more gzipped; the API 2.7 KB more, the view's writer and the jobs' list; the calibration's tables and view in, the menu 2.3 KB less). The table check went into the PC build's test rather than the image (1.5 KB). The saving is the walk's and the plugs' check, which add tables and words, not code (gates 5 and 6).

**Checked:**
- built for the Pico W, the Pico 2 W (944.3 KB) and the ESP32-S3-Pico, no new warning; `module_graph.py` VERDICT PASS;
- `host_test.py` VERDICT PASS: the calibration's tables checked whole, a broken table found; `tests/web_test_steps.json` is the firmware's tables, compared on each run (`--write-steps` writes it);
- on the stand-in, the pane shown, every step of the three parts from the view: the cup's (Next, its zero, the fill's Hold to dispense and the figure moving, It's full, Keep, Done, the capacity kept); the scale's (Start, Calibrating with its bar, the result's lines, Discard asking "Discard what was found?", nothing kept); a powder's (its page's start, another powder's part not shown there, the pause and Go on, the result as "Fine tube: Minimum, Was, A turn", Save storing its speeds) and a failing one ("Not calibrated", OK). Off its page the strip said "Calibrating", and its Open brought the sheet with its figure live. No script error.
- The discard dialog's picture renamed `page_discard.png` in both baselines: its words and keys unchanged.

**At the bench, 2026-12-04** (the owner: "Bench is ready", the servo gate not to be moved; the Pico W, and the ESP32-S3-Pico in the Pico 2 W's controller):
- `rc_run.py calibration_steps` (new): a part run through the menu as a person runs it, on the simulated scale, every screen written down (its `screen` text and its snap): an ask clicked, the fill turned two detents and clicked, a result's Back answered Cancel, then Back and Discard (nothing a scale or powder part finds kept; the cup's Keep stores its capacity). Each part on main's image, then on gate 3's, compared with every number taken out:
  - the Pico W: the scale's 8 screens, a powder's 7, the cup's 4, the same; the snaps the same pixel for pixel but one figure (the grains the scale's run took, 24 and 23);
  - the ESP32: the same 8, 7 and 4, the same; one figure (the cup holding 1.05 and 1.03).
- `menu_tour --compare`: the Pico W against its baseline, the ESP32 against the Pico 2 W's: no page differs by the gate. The pages that differ are the controllers' stored loads (the Pico W's Load "308" chosen since its baseline, as recorded in AGENTS.md; the ESP32's controller's Load 1 on NewProfile7 at 30.00), the Charge page and the focus on the powders' list.
- `reach`: VERDICT PASS on both. On the ESP32 it first missed the Change page's last row twice: its sweeps take as long as the simulated cup's lift and return (some 9 s; it had passed by 0.33 s on 2026-12-03), the page closing as the next throw began, as it does by design (unchanged by the gate). Fixed in the tool: the reading is held at the target while it sweeps (`sim weight`), so no throw begins under it.
- `api_check`: VERDICT PASS on both, the index listing `/api/v1/calibration/view` and the unit's four jobs. Over the network the view gives the step in the screen's words (`cup_on`, "Put the empty cup", "on the scale", Cancel, Next, 273 bytes).
- The portal served by the Pico W, a cup part started over the API: the strip "Calibrating" with Stop, its Open the step's sheet in the screen's words, its Cancel ending the part. No script error.
- Each unit's settings restored from a copy taken before, and compared: the same.

## Gate 4, 2026-12-04: the walk (with D4 and D7)

Branch `adr020_gate4`, from gate 3's and main. Built at the owner's word of the day ("continue with the development, until the end of ADR"); the gate's servo moved by nothing (the Pico W has none fitted, and the ESP32's gate is off in its controller's settings).

**Built:**
- **The ends as the servo's position**, 0 to 100 % of its travel (0.40 to 2.60 ms): `settings/gate`'s `shutter*_position` in place of `shutter*_duty`, converted by the settings' table (a field's `shown_scale` and `shown_offset`, for every interface: the API, the console, the menu, the export), given to a tenth; a value written as it reads keeps what is held. The EEPROM record unchanged (`release_records.py --elf` VERDICT PASS). The schema gives a field's `short_unit` (`%`, `/s`), which the menu and now the web's form show beside a figure. The web's restore reads an earlier copy's `*_duty` as positions (`unit.js`).
- **The servo task, one command queue:** a ratio, a placing of both shutters, one shutter followed at 25 % a second, a let-go; each command numbered, and a wait ends on its own number alone, so no write ends a mode's wait on a move it did not ask for (the move queue's fix).
- **`services/gate_walk`**, a job with steps (`job_steps`), registered only where the build carries a gate: the servos let go; the first pulse at the middle of each shutter's stored ends; each end moved by the knob's detents (0.5) or the web's slider, kept where the shutter is and written into `settings/gate` live; the speeds a step of a new kind, `control` (an action, Try it, and its settings' fields, each written live); Save the settings' save; a way out puts back what it found and lets the servos go. `job_steps` gives an adjust its range and a step a way out that asks.
- **The menu:** Settings › Servo gate's Set up row while Fitted is on; the walk's screens from its tables; the ends' rows move only their own shutter (D7), not while a job runs.
- **The API:** `/api/v1/gate/walk` with its view, start, answer, move and stop; the schema's actions, states and events; `PATCH /api/v1/gate` refused while the walk runs. api_v1.md follows.
- **The web:** the step's slider (− and + a detent, the slider's place sent one move at a time, following the unit's figure while no finger holds it), the control step (the settings' own field rows, `fieldRow`, taken out of the form so both draw one), the way out's question; "Set up by watching" over the gate's control, locked until Fitted; the set-up's gate step after Motors, as the scale's step (Fitted stored at once; the walk under it; Next and Skip), and Ready's "Servo gate: Fitted" or "Not fitted"; the 12864 says "Is a servo gate fitted? Answer on your phone.". **D4:** a job's view (the calibration's, the gate's) reads its resource when the stream's state says its job started or ended, never every 2 s while idle.
- **The stand-in:** `tests/gate_walk_mock.py`, its words the firmware's tables (`web_test_steps.json["gate_walk"]`), a recording from before this gate read with the new names.
- **The tools:** `api_check` calls the walk's actions: on a unit with the gate fitted it starts the walk and stops it at its first step, where the servos are only let go; on one without, its start is refused.
- The assistant's guide (`agent_guide.md`) names nothing of the gate: nothing to follow.

**Checked:**
- built for the three boards, no new warning; the Pico W's image 987.2 KB; `module_graph.py`, `host_test.py` (both jobs' tables) and `release_records.py --elf` VERDICT PASS.
- On the stand-in, the pane shown: the walk from Settings to Save (the first pulse 37.2, the slider to 20 followed at its speed, + a detent, the four ends written live, the speeds tried "1 of 3" to "3 of 3", a speed written, Cancel asking "Discard what you set?" and putting back what it found, Save storing); a reload mid-walk opening its sheet by the stream's state; the set-up's gate step "4 of 5" and Ready. Two fixes there: the sheet's title repeated by a step with none of its own; a walk running before the page was drawn not shown (a view now reads its job once when it is drawn while the job runs).
- **At the bench, the Pico W** (no servo fitted; Fitted turned on live for the walk): flashed; its settings the same but the four ends renamed, each converted (0.032 is 10.9 %, 0.09 is 63.6 %). The walk through the menu: Set up, Continue, the middle 37.2, four detents 39.2 (shown 39.3), two back, each Keep written live; **found:** the speeds step drew no rows (its screen was of the job's kind, which draws a figure; now the cleanup's control kind), fixed and seen: "Try it 2 of 3", the two speeds, a speed edited at the knob 3.0 to 4.5, Back asking the discard question (its safe answer focused), Discard putting every field back and returning to the gate's page. Over the API: start, the slider's move (37.2 to 28.2 to 20 in half a second), a detent, the four keeps, a speed by PATCH, Try, Save, the events (`started`, a `setting changed` for each write, `stored`, `stopped finished`). **Found:** the start's reply said `idle` (it says `starting` now, as the calibration's), and Save or a stop during a try waited out the rounds (1.5 s here; they now end at the next rest, the gate closed first: 0.23 s and 0.25 s measured); and the actions' usage had no example (added). Then `api_check` VERDICT PASS with the gate off and with it fitted (51 of 51 actions), `settings_roundtrip`, `reach` and `charge_cycle` VERDICT PASS; `menu_tour` differs only on the Servo gate page (saved into the baseline) and the two pages that differed before this gate. Its settings restored from the copy and compared.
- **The ESP32** (its gate off in the controller's settings): flashed; the same rename (the defaults: 63.6 and 27.3 %), nothing else; `menu_tour` the same but the gate's page, saved into the Pico 2 W's baseline, and the two known pages; `api_check` passed but for the examples, its image built before them (it takes them with gate 5's).
- A test release left in the local OTA server's folder since 2026-11-18 (2.0.2-64, the old candidates' numbering) was offered to every unit on this branch (2.0.1-53): moved to `logs/ota_server/not_served/`.

## Gate 5, 2026-12-04: the pulse let go after each move, and the plugs' check

On `adr020_gate4`, after gate 4's commit, at the owner's two answers ("After each move"; the check: "Build it"); the gate's servo moved by nothing (the Pico W has none fitted, the ESP32's gate is off in its controller's settings).

**Built:**
- **The rest:** outside a job the servo task lets both servos go 500 ms after a move ends (the ratio's ramp, a placing, a shutter's follow); while a job runs (a charge, the walk, the check) the pulse holds, asked again every half second. The console says each change, "Servo gate: pulses on" and "pulses off, the servos let go". The task names `activity` (its build file).
- **A step of a new kind, `choose`** (`job_steps`): a list the person picks one of, each choice its words and its answer, no key; the menu draws it as a list with Back as its title (the focus on the first choice), the web as a key for each, the API gives `choices`. The host test checks each choose has two choices or more, each with its answer.
- **The plugs' check**, the walk's other part (`check`), as "The plugs the wrong way round" designed it: by hand, the move, "Which way?", then Done, Swap (each shutter given the other's ends, stored at once, a `stored` event, and the check again) or Set up (on into the walk, which then puts back what it found at its own start, the swap kept). Settings › Servo gate's Check plugs row under Set up (while Fitted), the web's Check plugs button beside Set up by watching, in Settings and at the set-up's gate step; `POST /api/v1/gate/walk/start` `{"part": "check"}`. api_v1.md and AGENTS.md follow.
- **Three departures from the design, each small:** the check's move takes at least 1 s, so a gate whose middles lie near its quarter mark still visibly moves; it is held half a second at its end before the servos are let go, so the person sees where it stopped; the walk's copy of the gate's settings is 64 bytes (the record is 28), where gate 4 had 256: the Pico W's RAM had 96 bytes left, and the swap uses the same room. A copy that does not fit ends the walk with `reason` `failed` and a line on the console, a firmware's own mistake.

**Found and fixed at the bench:**
- **A job's view said `running: false` between its start's 202 and the job task taking it.** The web follows the view as soon as the 202 comes, and a first read in that window closed the sheet and called the page's end (the Pico W's view 30 ms after the start). The view now counts a start asked as running, its `part` and `step` null until taken: for every job with steps, the calibration's too. `api_check` reads the view straight after the check's start.
- The choose screen's model kept the job screen's Stop as its left softkey (the picture drew none, `screen` said `left="Stop"`): cleared, as the result's.

**Checked:**
- built for the three boards; `module_graph.py`, `host_test.py` (the choose kind's check, the tables' JSON written again) VERDICT PASS. The Pico W: RAM 99.89 % (288 bytes left), the image 969.4 KB by `size_report.py` (gate_walk 7.4 KB, servo_gate 4.9 KB, job_steps 0.8 KB).
- On the stand-in, the pane shown: the check's three ways (Done; Swap stored and the check again; Set up into the walk at its first pulse).
- **At the bench, the Pico W** (Fitted on live, no servo): two moves over the API, the pulses on and let go 0.49 s and 0.60 s after (the second move's ramp 0.1 s); the check over the API whole: refused while not fitted, the view `running` from the start, by hand, the move (1.5 s with its hold, the pulses held through it inside the job), "Which way?" with its three choices, a wrong answer refused 409, Both opened, Swap (the four ends exchanged, stored), the check again, Not both the same, Set up into the walk at its first step, Stop. On the screen: Check plugs, Continue, "Which way?" as a list, Both opened, Back at the swap's question ending it with nothing changed. On the unit's own web page: Check plugs, Continue, the move, "Which way?", Both closed, Done, back on the gate's page. `menu_tour` the same as gate 4's (the two pages that differed before), `reach`, `api_check` with the gate off and fitted, and `charge_cycle` VERDICT PASS; settings restored from the copy. The servo task's stack: 504 bytes never touched after a print (772 before one), the least of any task now; the Pico W has no RAM to give it more.
- **The ESP32:** flashed, its settings the same across it; `api_check` VERDICT PASS (the examples gate 4 added, with the check); `menu_tour` the same but the Charge page and the powder's calibration page, as in gate 4's tour: that controller's load (Target 30.00, NewProfile7) where the Pico 2 W's baseline has AR2209 and no target.

## Gate 6, 2026-12-04: the actions' choices in one format (D3, measured and reduced)

On `adr020_gate4`, after gate 5. D3's design drafted and approved ("Build it whole"), then measured again before anything was built: the saving counted the 21 saves and reverts the settings already write; for the 30 actions written by hand the tables would make the schema some 0.5 KB larger, and the handlers' checks give 1 to 2 KB at most. Reduced to its one defect at the owner's word ("Fix the format only"); the measurement is in the README ("Gate 6's design").

**Built:**
- The calibration's `part` and `answer`, the Wi-Fi join's `auth` and the set-up's `step` give their choices as `{value}` objects, as every other choice and as api_v1.md says. `unit_api.py` could not check their bodies before (a `TypeError` on a string choice), nor the stand-in, which checks each body it is sent with it.
- The stand-in: its recording's four choices as the unit now gives them, and the set-up's `gate` step, recorded before gate 4; the walk's parts and answers in the schema it serves taken from the firmware's tables (`web_test_steps.json`), so they follow it (they still said gate 4's).

**Checked:**
- On the Pico W: every action's choices objects, and `unit_api.py` taking a right answer and refusing a wrong one with `not_a_choice` for each of the four, on the unit's schema and on the stand-in's; the largest schema item 1,097 bytes (a chunk holds 1,526); `api_check` VERDICT PASS. The stand-in served the walk's two parts and ten answers, and the set-up's five steps.
- **The ESP32, the image for the owner's test:** the final commit's (`2.0.1-59`, `61314d26`) flashed at the owner's word ("Yes, flash it"), its settings the same across it and after; `api_check` VERDICT PASS; `menu_tour` the same as gate 5's (the controller's load on the Charge page and the powder's calibration page). The gate off throughout.

## Closed, 2026-12-04

At the owner's word ("Test together with the ADR-020. I need you to assume the code is good, and make sure the code base is production ready. I could raise minor issues tonight but it should not game breaking changes"). Every gate built and proven at the bench with no servo moved; D3's tables measured and dropped (gate 6). The test of a real gate is the owner's, at the PR's review, on the ESP32 with an image of this branch merged locally with ADR-022's (`sign_off.md`; ADR-022's own rows after it). A finding there is fixed in this PR.

## The owner's test of a real gate, 2026-12-04

On the ESP32 in the Pico 2 W's controller, with the gate fitted. Which image it ran was not said: the sheet was written for `2.0.1-65`, and the release review's `2.0.1-73` (#163, which changed how the walk takes a Save or a Swap given twice, or with a stop) was on the unit the same day. The owner signed it off: "I have tested the servo gate calibration function and I'm happy with the change." No finding was reported, so nothing was changed. Row 12 of `sign_off.md`, Claude's `charge_cycle` with the gate, was not run.
