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
