# ADR-026: an acceptance threshold of its own, and weights compared as they are read

Status: **Built** 2026-12-30, its one gate proven on the PC, the Pico W and the ESP32-S3-Pico the day it was drafted and approved ([progress](progress.md)). The owner's own try, the LEDs' colour among it, is at the PR's review. Read in the code at `a3c32b03` (main, v2.1.5) before it was built.

## What we want

- **A. Two settings where there is one.** The fine stop threshold says when the fine trickler stops. A new acceptance threshold says how far off the final weight may be and still be good. Today one number does both.
- **B. A weight on the limit is judged the same at every target.** Today float rounding decides it, for the verdict and for the fine trickler's stop.

## Owner's direction

- 2026-12-30, on taking up the second point of issue #170, declined in ADR-025: "I decided to implement the last change per user's request".
- 2026-12-30, on what each is: "acceptance threshold will only influence the final status (pass/fail) and the LED colour, and the stop threshold is always considered as an offset between the target."
- 2026-12-30, on whether the acceptance could be derived from the forecast or the auto-tuner: asked, answered no (below, "Considered and not taken"), and the summary with both set by the person asked for.
- 2026-12-30, on the comparison: "I think that's a bug. A rule of thumb is never compare the floating point number with an exact number. The comparison should always be rounded to the nearest DP."
- 2026-12-30, on which rounding: "I think we should use round instead of ceil/floor to keep it consistent with its displayed value. 0.011 is acceptable for 0.01 threshold."
- 2026-12-30: "Write ADR-026", with the verdict as displayed and the fine stop at 0.001.
- 2026-12-30, on the draft: "Approve."

## The issue

Issue #170's author stops 0.03 to 0.04 early, "to end up at my target charge", and accepts throws within 0.01. They made the acceptance a variable of its own in v1.20, and set it to 0.011 so that 0.01 off passed.

## Why here

Every ADR before it is closed but ADR-005, which waits on its trigger. The change is in the charge (`src/services/charge`, `src/services/charge_control`), one field and two comparisons, with what shows and describes them.

## What we know

### One number, two jobs

| Where `fine_stop_threshold` is used | Its job there |
|---|---|
| `charge_controller.c`, `reached()`: the fine trickler stops | Stop |
| `charge_mode.c`, `charge_mode_give_verdict()`: good, over, under, and the LEDs' colour | Acceptance |
| `charge_mode.c`, the auto-tuner's tolerance (two `charge_tuner_init()` calls and one assignment) | Acceptance |
| The setting's description, its row on the screen, code `c6` of a v1 backup, the assistant's guide | Both |
| `fine_threshold` in a throw's record | Stop |

- **An early stop is not a wide acceptance.** The throw ends on the scale's reading, with the forecast on too, so powder still lands after it. Stopping early cancels that. On ADR-009's twin with the forecast on, throws stopped at the target averaged 0.048 over; stopped 0.03 early, 0.019 over.
- **The tuner predicts nothing.** The forecast tracks the powder still falling and only slows the fine trickler. The tuner counts good throws in windows of 25 and moves the fine Kp and Kd. It never writes a threshold.

### The limit is decided by float rounding

Both comparisons are a strict "less than" between floats. A weight exactly on the limit falls either way, by its target. Computed with the firmware's own arithmetic on a 0.01 scale:

| Target | Limit | Low side | High side |
|---|---|---|---|
| 30.00 | 0.01 | 29.99 under | 30.01 over |
| 42.50 | 0.01 | 42.49 good | 42.51 good |
| 29.81 | 0.03 | 29.78 good | 29.84 over |

Over the targets from 5 to 100, a throw exactly on the limit is good for 35% of them at 0.01, 36% at 0.02, 68% at 0.03 and 32% at 0.04. The fine trickler stops exactly at its threshold for the same shares, and a step later for the rest. This is why the issue's author typed 0.011, and why the assistant's guide says to choose a value half a scale step off.

The A&D's 0.02 steps never land on 0.03 with a target it can show, so the default hides it there.

### The record

`eeprom_charge_mode_data_t` is 88 bytes since ADR-025: `backlight_follows_status` at 84, then three bytes of padding.

## What we do

**One gate.**

### A. `acceptance_threshold`

- **A number in `settings/charge`, group Thresholds:** "Acceptance threshold", 0 to 10, 0.03 on a new unit. It may be below or above the fine stop threshold.
- **It decides** good, over and under, the LEDs' colour with them, and what the auto-tuner counts as good. It moves no motor.
- **`fine_stop_threshold`** keeps its name, its place and its value, and decides the fine trickler's stop alone.
- **Their descriptions say what each is for:** a steady miss over is corrected with the fine stop threshold, not by widening the acceptance.
- **On the screen,** a row "Acceptance" in Settings › Charge, under Fine stop. Without it a person with the screen alone could no longer set how a throw is judged. The page shows four rows and has four, so Forecast moves below the edge and is reached by turning on.
- **On the web,** the form shows it from the schema.
- **In a throw's record,** `acceptance_threshold` beside `fine_threshold`: what the throw was judged by.

### B. The two comparisons

- **The verdict is what the screen shows.** The weight is rounded as the screen rounds it, to Decimal places. A throw is good when that is no further from the target than the acceptance threshold. At two decimals and 0.01, a throw 0.011 off is good, and so is one 0.014 off: the screen shows both as 0.01 off.
- **The acceptance threshold itself is not rounded to those decimals,** only to 0.001. Rounded with the weight, 0.025 would let through a throw 0.03 off, and 0.035 one 0.04 off.
- **Decimal places so has a say in the verdict:** on a scale with three decimals, a person who wants the third judged shows three. Its description says so.
- **The fine trickler stops at the threshold or nearer,** compared in thousandths, whatever the screen shows. It is a motor's control, not a figure a person reads: the decimals shown must not move it, and a scale's third decimal is used.
- **The stop's weight is worked out once, as the throw starts,** so the comparison each millisecond costs what it does today. It gave the same answer as rounding each time in all of 3.7 million computed cases.
- **0 is allowed in both:** an acceptance of 0 passes a throw the screen shows at its target; a fine stop of 0 stops at the target.
- **The verdict is a function in `charge_control`,** plain C, so the PC build can test it. `charge_mode.c` calls it.

### The auto-tuner

`charge_tuner.c` is not changed: not its method, its constants or its windows. AGENTS.md keeps the tuner and how the charge mode drives it from any change without the owner's word. Approving this ADR gives it for these two, both in `charge_mode.c`:

1. **Its tolerance comes from the acceptance threshold.** Judged by the fine stop threshold, a unit at 0.04 and 0.01 would have the tuner keep gains whose throws the LEDs show as bad. It is handed the largest miss the verdict passes and half a displayed step, so its own "less than" counts as the verdict does: the same in all of 1.0 million computed cases, weights exactly halfway between two displayed ones left out.
2. **It begins afresh when that tolerance changes,** as it does at a change of target. The share it holds its gains by was counted with the old one. The gains it has kept are in the powder's profile, so they are not lost.

Known and left as it is: a change of the fine stop threshold does not begin it afresh, today or after this, so throws from both stops are judged together.

### The record, and a unit that updates

- **Appended at 88,** a float past the padding: the record is 92 bytes. No earlier field moves.
- **An updated unit's acceptance starts at its own fine stop threshold,** so its limit is the one it had. This holds from v1.21 and from every v2 release.
- **Copied once.** The field's default in the record is -1, "never set", as `cup_capacity`'s is. After the load, a -1 is given the fine stop threshold's value and stored. No one can write -1, so once set it is the person's.
- **Not told by the load having migrated the record:** the next version that appends a field migrates it too, and the copy would then write over what the person set.
- **A record that did not read is not written over** (ADR-017): the unit runs on 0.03 and stores nothing until the person does.

### Backups

- **The web's restore gives an older file's acceptance its fine stop threshold,** for a v2 file without the field and for a v1 file's `c6`. Left out, a unit's acceptance would stay as it was: a backup judged at 0.011 would restore to one judging at 0.03, with nothing said.
- **A write over the API that names only the fine stop threshold changes only that.** The unit does what it is asked.

### What is told

- **api_v1.md:** the new field in the settings and in the throw's record, and an exception written beside the rule it breaks, "a field never changes its meaning": `fine_stop_threshold` no longer sets the tolerance. A script that set the tolerance through it now writes `acceptance_threshold`.
- **The assistant's guide:** the fine stop threshold is a control the assistant may tune, from the median `fall`; the acceptance changes only at the person's word. Its advice of half a scale step off goes, as rounding no longer decides.
- **The schema's words** that still say "within the fine stop threshold" or "the tolerance": the good throw's colour, the auto-tuner's switch.
- **`docs/releases/next.md`,** crediting issue #170: the new setting, the changed meaning for scripts, and the throw on the limit.

## What changes for a unit that updates and touches nothing

- **A throw exactly on its limit is good,** where it was good for some targets only.
- **On a scale with more decimals than the screen shows,** a throw up to half a displayed step past the limit is good, as the screen shows it.
- **The fine trickler stops exactly at its threshold for every target,** where for some it waited for the next step. Some throws there end one scale step earlier.
- Nothing else: the same limits, the same gains, the same forecast.

## Considered and not taken

- **The acceptance derived from the forecast or the tuner.** It is what the person requires; nothing the unit measures can tell it. Derived, a worse-tuned unit would have a wider limit and still show green.
- **The fine stop threshold derived from the throws.** ADR-009 tried it on the twin, against a stop at the target: the last throws' overshoot aimed off. It centred the mean, brought back 12 to 28% unders on the rig nearest the bench's unit, and widened the grouping in most cases. It would also move the stop while the tuner judges gains.
- **"Less than" kept, and 0.011 or 0.015 advised.** The person would have to know about floats.

## How the unit shows it works

One unit is enough (the application layer), on the simulated scale, when the owner says the bench is ready. Settings are written live and put back by their reverts.

- **On the PC:**
  - the three boards build; `module_graph.py`; `release_records.py --elf`;
  - `host_test.py`: the charge records of v1.21 (52 bytes), v2.0.x (80), v2.1.0 to v2.1.3 (84) and v2.1.4 and v2.1.5 (88), each with a fine stop of its own, read with every field kept and the acceptance equal to it, stored at 92; a second start after the fine stop is changed, the acceptance not moved;
  - `host_test.py`: the verdict, on the limit and a step past it, both sides, at two and three decimals, with 0, 0.01, 0.011, 0.025 and 0.03; the tuner's tolerance against it;
  - `step2_sim.py`: the C and its Python twin, both with the new stop, call for call;
  - the web's restore on the stand-in: a v2.1.5 file and a v1 file.
- **The verdict on the unit,** the weight set by `sim weight` as the throw pours, target 10:

  | Fine stop | Acceptance | Weight | Verdict |
  |---|---|---|---|
  | 0.04 | 0.01 | 9.99, 10.01 | good |
  | 0.04 | 0.01 | 9.98, 10.02 | under, over |
  | 0.04 | 0.01 | 9.97 | under: stopped by its threshold, not accepted |
  | 0.01 | 0.03 | 10.03 | good |
  | 0.01 | 0.03 | 10.04 | over |

  Each throw's record gives the thresholds it was thrown and judged on, and the LEDs' colour goes with the verdict.
- **The tuner on the unit:** with it on, the acceptance changed between two throws, and the console says it begins afresh; the fine stop changed, and it does not.
- **An update on the unit:** its fine stop set to 0.04 and stored on v2.1.5, then this build. The acceptance reads 0.04 and is stored; the fine stop changed and a restart, and it still reads 0.04.
- **A record that does not read,** on a `-DRC_TEST_RECORD_DAMAGED=ON` build: the unit runs on 0.03 and stores nothing.
- **The usual proof:** `menu_tour --compare` (Settings › Charge alone changes, its picture saved in the same commit), `reach`, `charge_cycle`, `settings_roundtrip`, `tuning_check`, `api_check`, each `VERDICT PASS`.
- **The guide,** rehearsed as ADR-016's gate 2 was: an assistant with only its frame, throws landing over by a steady amount (`sim lag`). It moves the fine stop or the gains, and asks before it touches the acceptance.

**Not shown by this:** real powder. The simulated scale shows that each threshold does its own job, not how well a unit groups with a given pair.

## Not in this ADR

- **A fine stop threshold suggested to the person** from the last throws' `fall`, shown and not applied. The figures are recorded already. It needs a design of its own, as the fall changes with the powder and the threshold is one for the unit.
- **Thresholds per powder or per load.**
- **The tuner beginning afresh when the fine stop threshold changes.**
- **The coarse trickler's stop,** which compares floats too: a step of the scale does not matter there.

## At the end

The gate is closed when the proof above has passed; the owner tries it at the PR's review. A reply to issue #170 is drafted for the owner to post: both settings, that 0.01 now means 0.01, and what to set for a stop 0.03 or 0.04 early.
