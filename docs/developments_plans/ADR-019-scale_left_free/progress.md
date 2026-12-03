# ADR-019: progress

## Gate 1: the reader owns the line, and the zero is sent in a quiet

Approved 2026-12-03 ("Yes you shall start working on the ADR-019"). The bench: the Pico W on its own controller, on v2.0.1, with the owner's G&G JJ223BF read since that day (its controller's jumper set by the owner; C3 = 6, C4 = 33, 9600 8N1). The JJ223BF is a reference, not the JJ100B most users have: no figure of it is built in (the owner).

**How a dropped command is counted, hands-free.** A zero is seen only when the pan reads off zero before it, which takes a hand at the pan for each one. The G&G's unit command (`!s`) changes the unit in every frame it sends after it (its last three characters before CR LF: " GN" on the bench), so the unit sees by itself whether each command was taken. So the reproduction counts `!s` taken and dropped, 50 with the poll running and 50 with it stopped; the zero itself is checked with the owner's hand at the end. The scale's unit is put back to GN after.

What the reproduction needs, built first: the console's `scale ask off|on` (the reader's poll stopped and started again, never stored) and `scale send <text>` (one command to the scale, CR LF added), and `rc_run.py`'s count.

**The tools, built 2026-12-03** (`adr019_gate1`): the console's `scale ask on|off` and `scale send <command>` (`remote_control.c`; the reader's switch in `scale_reader.c`, given by `scale.h`), and `rc_run.py scale_commands [--count n] [--scale-command c]`. Flashed by the probe onto the Pico W (2.0.1-5-dirty). The JJ223BF's `!s` steps its unit around GN, ozt, ct, mg, g, oz, dwt and back to GN, each step seen in the next frame.

**First count, 21:00, 50 `!s` each way:**
- **Asked** (the poll at 250 ms, each `!s` at a random point of it): **50 taken, 0 dropped.**
- **In a quiet** (the poll stopped, 0.6 s before the command and after it, then one `!p`): the first 18 taken; then at the 19th the scale's frames read `--C.AL--`, then `C--.---F`, then `C--.---H oz` for the rest: 21 taken and 29 "dropped", all of them in that state. The scale was still sending `C--.---H oz` a minute later, read as no number. Whether the scale began its calibration by itself or by a hand at it is the owner's to say; the run sent only `!s` and `!p`.
- So on this scale and this command, asking every 250 ms dropped nothing. The zero (`!t`) is not yet counted.

**Second count, 21:03, 50 `!s` each way:** asked, **50 taken, 0 dropped**; in a quiet, 36 taken and 14 not, the scale again going into its calibration part-way (`C-----F  mg`, then `C-----H`), 41 s into the quiet (the first count: 23 s). **The owner: "I didn't touch it"; the JJ223BF calibrates itself and "may enter the calibration at any time. You don't need any special design around it as this unit is not recommended due to the very long measurement lag."** So nothing is built for it.

**What the two counts say:** 100 of 100 `!s` taken while the reader asked every 250 ms; every `!s` sent in a quiet before the scale's own calibration taken (18 and the rest of the second's before it). The owner's account, commands dropped while the scale is asked, is not shown on this scale with this command. Seen, not designed for: both calibrations began in a quiet, none in some 220 s asked.

**The zero, with the owner's 50 g on the pan, 21:14 to 21:19** (the owner: "I don't think your previous test is actually testing the real stuff"; the unit command, `!s`, is not what fails):
- **The scale's own tare key while the reader asks every 250 ms: not taken,** twice (the owner: "it beeped but nothing happens"; then with the weight off, "tare is not responding").
- **The scale's own tare key with the asks stopped (`scale ask off`): taken** (the owner: "display went to 0. The tare is responsive now"); the reading 0.00 when the asks began again.
- **The unit's zero (`!t`) while the reader asks: taken, twice of twice:** 771.56 to 0.00 in 0.22 s; -771.58 to 0.00 in 5.1 s.

So on this scale the asks block the scale's keys, the tare among them, and not the zero the unit sends. Two serial zeros are few; none was lost.

## Gate 1 built (re-gated): the unit's state, and the G&G asked only while its weight is wanted

**Gate 1 closed 2026-12-03**, shown on the Pico W with the G&G as below. Not run: the A&D's frames (the A&D is a scale not asked: the reader's path for it is v2.0.1's, its asking switch on from the start and never turned), the motors' phase of `scale_frames` (its most pour past the cup's), and the set-up's scale step on the screen (the web's reads through `scale_read_weight`, which `api_check` ran).

Built 2026-12-03 on `adr019_gate1` (`f274915b`, then `ac63ac23` for `rc_run.py scale_zeros`), flashed by the probe onto the Pico W (2.0.1-10-dirty). `tools/module_graph.py` and `tests/host_test.py` end `VERDICT PASS`.

On the Pico W with the G&G JJ223BF, 21:38 to 21:52:
- **The quiet:** asked for the first 5 s after the start, then `asks=0` and no frame on the line. An explicit read (`state`) began the asks again and had a reading asked since in 0.22 s; the asks stopped 6 s after the last read.
- **What does not hold it:** the event stream followed for 14 s and three GETs (`system`, `charge`, `network`): the asks stayed stopped, the stream's weight `null`.
- **The state:** `idle` after 5 minutes with no person's cause (the console's reads are none); `attended` after a write (an agent's hello); `busy` through a charge on the real G&G (`asks=1` throughout), `attended` after its stop. The load's target put back after (`saved=true`).
- `charge_cycle` passed (30.000 of 30.000); `menu_tour` differs only on the Charge page and Calibration › Powder, each byte for byte the v2.0.1 tour's (the load the unit chose).
- **The scale's keys at an idle unit with the web's Trickler page open: they respond** (the owner, 21:53: "Keys respond").
- **The unit's zero while the scale is asked** (`rc_run.py scale_zeros --count 10`, the owner's 50 g put on and taken off, `state` read every 0.3 s throughout): 10 taken, 0 not, each in 0.6 to 1.0 s but one in 3.5 s; `VERDICT PASS`.
- `api_check` passed (21:58, the local OTA server up): 48 paths read twice as the schema says, 47 of 47 actions called, the restart's boot new. Its cup check had first refused it on a drop the JJ223BF's own calibration made in the reading (0.00 to -3122.15, nothing poured); the owner's word cleared it ("Yes, cup is empty").
- **The state's transitions, 21:59 to 22:05** (one console session, nothing else on the unit): `attended` 47 s after `api_check`'s restart; `idle` 5.5 minutes later with `asks=0`, and a read then had a fresh reading in 0.19 s; `attended` after one knob turn.
- **Settings › Scale:** opened at an idle unit (`asks=0`), its Reading row says "no reading" at its first draw and the weight 2 s later (`asks=1`); closed, `asks=0` 7 s later.
- **The rhythm while asked** (`scale_frames --idle 60`, the Scale page open): 239 frames in 60 s, all numbers, one for each ask at the driver's 250 ms; between them 160 or 320 ms (the scale's own tick), as v2.0.1's at 20:49 (9 of 160, 10 of 320, 1 of 319). The reader's asks while asking are v2.0.1's code unchanged. The motors' phase was not run: its most pour, 2,940 gr, is past the cup's 600, and gate 1 changes nothing of the motors.
- **A charge begun in the quiet** (22:20, the hopper empty): `asks=0` before it, `asks=1` and `busy` a second after its start, its zero found from 10 fresh readings and the pour begun 2.7 s after its start (the least 10 readings take); stopped, `attended`. Poured 0.0.
- **The owner's real throw on the G&G: opted out** (the owner, 2026-12-03: "I'd like to opt out the powder throw for this change, if you can prove the throw part is unchanged"). Shown from the diff against v2.0.1: the charge is busy from `activity_job_begin` before its first use of the scale to `activity_job_end` after its last, so the weight is wanted and the reader asks throughout and the quiet's stop never runs within it; the asks, the frame's path to a reading and the pour's reads are v2.0.1's code, the waits given only a count and a tick that change nothing they return; the rhythm is v2.0.1's (above). What differs is a charge's start in the quiet, shown above.
- **The scale's zero, the bench's JJ223BF:** at 22:17 to 22:18 it took no zero, the unit's or with its asks kept on, its frames all `-50.001 g`; the owner set it right at its own tare key (22:19). The scale's, not the quiet's: the zero is written at once whether the scale is asked or not (`scale_ask_zero`).
- The JJ223BF calibrated itself a third time, again in a quiet, and stayed at `C----.-H` with the owner's 50 g on the pan until the owner set it right; nothing is designed for it (the owner).

## Gate 2: the LEDs dimmed when idle

**Gate 2 closed 2026-12-04**, built on `adr019_gate2` (`58d3d63f` to `467a4c83`). The default time is 5 minutes (the owner, 2026-12-03, choosing it over 15 minutes and never).

**What was built:**
- **The attended time is the person's setting:** `dim_after_minutes` in the LEDs' record (`settings/leds`), from 0 (never idle) to 240. The LEDs hand it to the unit's state at their start and at each write (`activity_set_attended_ms`). The record grows from 20 to 24 bytes: the field is appended past the old tail padding (`aligned(4)`) and after the test build's field, so `tests/release_records.py` finds every floor's fields where they lay. On the screen it is Settings › Display › Dim when idle: Never, or 1, 2, 5, 10, 15, 30 or 60 min; another value written over the web is shown as it is.
- **A brightness over the colours, never colours sent to dim them.** The LEDs keep the colours last asked for and paint them at a brightness from 0 to 255, applied squared so the fade looks even. A timer looks every 20 ms. Idle fades out over 3 s; anything else fades in over 0.5 s, the owner's word ("Can you make the light smooth transition as well?"). A look that finds the LEDs' lock held waits for no one: the next look tries again. A mode's colours are painted at the brightness of the moment; a job is busy, so it is lit.
- **The first touch only wakes:** a turn or a press of an idle unit marks it attended and does nothing else (`menu.c`).
- **The console's `leds dim|lit|auto`** holds the lights dimmed or lit, or lets them follow the state, to watch the fade. Nothing is stored. `rc_run.py` wakes the unit first (a press of Back) where a tool's first press must count: in `reach` and in `pin_check`.

**On the Pico W** (the bench's controller with the G&G; 2.0.1-20, `da104f5e`, flashed by the probe, 22:42 to 22:51 on 2026-12-03):
- **Settings:** the copy before and after the flash differs only by the new field, `dim_after_minutes` read as 5: the 20-byte record found and the field defaulted.
- **Tour:** `menu_tour --compare` differs on three pages. The Display page has its new row. The Charge page and Calibration › Powder are, byte for byte, the v2.0.1 tour's (the load the unit chose). The Display page was saved into the baseline.
- **Tools:** `reach` and `charge_cycle` pass.
- **The first touch:** at 1 minute the unit was idle after 65 s. One turn left the focus where it was and the unit attended.
- **A restart:** the setting stored at 2 was read back as 2 after it, then put back to 5.
- **The fade in** (`db035138`) and `leds` (2.0.1-21-dirty, the same code as `467a4c83`) flashed at 23:36. The demo dimmed and lit the lights every 10 s; the owner: "Looks smooth and very good".

**On the ESP32-S3-Pico** in the Pico 2 W's controller with the A&D (2.0.1-22, `467a4c83`, flashed through its USB, 23:41 to 23:58). The owner: "I want you to verify on ESP32 as well, and skip Pico 2W."
- **Settings:** the copy differs only by the new field, read as 5.
- **Tour:** `menu_tour --compare` against the Pico 2 W's baseline differs on the same three pages as the Pico W's. The Display page was saved into the Pico 2 W's baseline from it, since the ESP32 draws every page as the Pico 2 W.
- **Tools:** `reach` passes once the load points at a calibrated powder (AGENTS.md, the ESP32's controller), and `charge_cycle` passes.
- **The first touch:** idle after 65 s at 1 minute. One turn only woke it.
- **The fade:** the same demo, six times; the owner: "Looks good".

**The setting takes effect at once** (2026-12-04, 01:05 to 01:09, the ESP32; the owner asked whether the 12864's setting updates immediately):
- **At the knob, Never:** 1 min stored and Never chosen; still attended 70 s later.
- **At the knob, back to 1 min:** still attended 50 s later, idle at 65 s. The time runs from the press that chose it.
- **Over the web:** with the Display page open, a PATCH of 2 minutes, not saved, showed "2 min" on the row 2 s later, with no press. The web's revert put "1 min" back.
- **Not changed:** a write from the console's `setting` marks no one at the unit. Lengthening the time there while the unit is idle leaves it idle until the next press or write over the network. That way is a test tool's alone.

**On the PC:** `tests/host_test.py`, `tools/module_graph.py` and `tests/release_records.py --elf` (both Pico images) end `VERDICT PASS`. The Pico 2 W's and the ESP32's images build.

**Not run:**
- The Pico 2 W itself, by the owner's word; its baseline's Display page comes from the ESP32.
- A charge's colours seen at the unit: a job is busy, so the lights are lit, by the code.

## Gate 3: the web's Zero while a throw waits for zero

**Gate 3 closed 2026-12-04**, and with it ADR-019, built on `adr019_gate3` (`a667644e`) from gate 2's branch. The owner: "Continue with gate 3, and I will review the PR at the same time".

**What was built:**
- **The page's Zero** (`trickler.js`) is enabled while no charge runs, and in `starting` and `zeroing`: the throw waits for zero, and a zero puts right a drift. It is disabled while a throw pours (`charging`) and while the unit waits for the cup, where a zero would start a throw on whatever is on the pan.
- **The API's rule is unchanged.** Past 5 times `zero_mean_margin` it refuses (`409 weight_off_zero`), and the page shows the unit's own words, which end "or zero at the unit". No firmware changed but the page.
- **The stand-in** (`tests/web_test.py`) waits for zero as a unit does: each throw begins in `zeroing`, and moves on once the scale reads zero. `--drift <weight>` holds a crept zero at each charge's start until it is zeroed. A zero is judged by the unit's rules: busy while a throw pours or the unit waits for the cup, and the band in `starting` and `zeroing`.

**On the stand-in** (2026-12-04, 01:12 to 01:16), in the browser pane:
- **A drift of 0.05:** the throw waited in Zeroing at 0.05 with Zero enabled. Zero answered "Zeroed." and the throw poured.
- **Zero through the throw:** disabled in `charging`, `waiting_for_cup_removal` and `waiting_for_cup_return`; enabled again in the next throw's `zeroing`.
- **A drift of 0.5,** past the band of 0.1: Zero answered "Not zeroed: the scale reads 0.5; over the API a zero puts right only a drift; empty the cup or put it on, or zero at the unit", and the throw went on waiting.

**On the ESP32-S3-Pico** (2.0.1-24, `a667644e`, flashed through its USB; the settings' copy unchanged by the flash), 01:21 to 01:23. The simulated scale held a drift (`sim weight`); the load pointed live at a calibrated powder, put back after:
- **A drift of 0.05:** the unit waited for zero at 0.05, and the page's Zero was enabled. Pressed at 01:21:24, it answered "Zeroed.": the unit took the zero.
- **The throw moved on:** a forced weight is not cleared by the simulated scale's zero, so the console let it go at 01:22:25, as the scale would read nought after a zero. The throw poured from 01:22:27 and ended 5.000 of 5.000.
- **Zero through the throw:** disabled from `charging` through `waiting_for_cup_removal`; enabled again when the charge stopped.
- **A drift of 0.5:** at 01:22:55 the page's Zero answered "Not zeroed: the scale reads 0.5; … or zero at the unit". The unit logged its refusal (`409 weight_off_zero`). The throw still waited at 0.500 a minute later, when it was stopped.
- **The run's own end:** `VERDICT FAIL`, on its last lines alone. The `sim off` and the load's revert were sent at once after the stop, while the charge was still ending, and were refused (`busy`). The simulated scale went off with the next line; the load was reverted by a second run (01:24). The settings were then compared with the copy taken before the flash: `VERDICT PASS`.

**Not run:** a real scale's drift on a unit. The unit's zero through the asks was counted on the G&G in gate 1 (10 of 10), and the API's rule is the one review D3 built.
