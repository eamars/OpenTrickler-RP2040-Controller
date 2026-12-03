# ADR-018: a charge that never falls behind its scale

Status: **Built**: closed 2026-12-04 with gate 3 waived (the owner: "Can you also close the other open ADR with gate 3 waived?"; [progress](progress.md), "Closed"). Approved by the owner 2026-12-02 ("Approve ADR-018, start gate 1 on the Pico 2 W"); gate 1 closed the same day; gate 2 approved that evening and built by way b on `adr018_gate2`, proven on the Pico W and the ESP32 ([progress](progress.md)); gate 3 to be settled. Written 2026-11-30 from what ADR-007's gate 7 found ([its progress](../ADR-007-esp32_s3_pico/progress.md), "A charge that hangs the ESP32"); both its problems reproduced on the Pico W and the ESP32 on 2026-12-02, before the approval.

## What we want

- **A charge never holds the unit.** Whatever the powder, the web, the console, the Wi-Fi and the stop answer through a charge, on every board.
- **A reading's work stays within a bound of its own,** whatever the scale's rate, so the charge's 1 ms loop keeps its own pace and never stops yielding. The controller's period is never tied to how often the scale reports, and a slow scale is supported as a fast one is (the owner, 2026-12-02).
- **A throw that cannot reach its target is told at its start,** not left creeping at the tubes' least speeds.

## Owner's direction

- 2026-12-02, gate 2 approved with the agent's proposal: a reading's work at most 10 ms on every board, by way a. With it: "make sure your test is not assuming the fastest responding scale. Slower scale must be supported. The controller response period should NOT be coupled with the scale reporting time."
- 2026-11-30: "Yes, both", to the ESP32's part fixed in ADR-007's gate 7 (only the motors' task kept on core 1) and the charge's part "as its own ADR".
- 2026-11-29 (ADR-007, gate 4): "Please don't use profile with 0 gain. It won't work."
- 2026-11-28 (AGENTS.md): the auto-tuner is not touched and not studied; an agent may propose, with its justification, and builds nothing on it before the owner's word.
- ADR-009: the charge controller in C is judged call for call against `tools/charge_sim/step2.py` (`tests/step2_sim.py`).

## Why here

After ADR-007, which found it: one ADR is open at a time. ADR-007's gate 7 already keeps the ESP32 from going silent, so what is left is the charge's own, on every board.

## What we know

Measured on the ESP32-S3-Pico (ADR-007, gate 7, its image at `-O0`), and on 2026-12-02 on the Pico W and the ESP32 alike (below, "Reproduced"); read in the code at `622fd054`.

- **The loop.** The charge's wait (`charge_mode.c`, `charge_mode_wait_for_complete`) paces itself by `vTaskDelayUntil(&wake, 1 ms)`: an iteration longer than its millisecond leaves the wake time behind, and the task blocks no more until it has caught up. It yields only to tasks of its own priority (6, the menu's) meanwhile.
- **The work that grows.** On each reading the controller's `choose()` calls `fit()` when no weight a turn is carried: four rounds over every 10 ms parcel the fine tube has turned since the quiet (up to 2,048, 20 s), each placed among the readings by a binary search in doubles. Its cost grows with the throw's length.
- **Who reaches it.** Only a powder never calibrated: a carried weight a turn (the powder's own, or a throw's of this charge) skips the fit. The setting refuses a weight a turn below 0.001; powders 4 to 7 come with 0 (`profile.c`'s defaults), and with every gain and speed 0. **And only with the auto-tuner or the forecast on:** the fit works in the throw's room, which the charge borrows only when either is on (`charge_mode.c`, `room_used`); both are off by default. With both off no reading's work grows.
- **The cost:** a sane powder's first throw with no weight a turn (AR2209's gains on NewProfile4, live) took **81 ms** at its worst reading (mean 24 ms); a throw with a weight a turn carried, 8.5 ms at most. The simulated scale reads every 100 ms; the A&D some 20 times a second.
- **A throw that cannot reach:** on NewProfile7 and on NewProfile4 as a fresh unit has it, the tubes still turned (the coarse at 0.49 rev/s falling with the error, the fine at 0.010): the throw was given gains and speeds by the charge's set-up with the auto-tuner on ("the tuner begins afresh from kp 0.0000"), not studied here. A tube at its least speed would take tens of minutes; the fit's cost had the loop behind within seconds.
- **What it did.** On the ESP32 with every task of ours on core 1, the web, the console and the Wi-Fi task stopped and ESP-IDF's task watchdog reported IDLE1 starved every 5 s, until a restart. With only the motors' task on core 1 (ADR-007, gate 7) the web answered every read in 0.05 s at most through 170 s of it, and the charge was stopped from the console; the console's replies waited for the stop, and ESP-IDF's watchdog reported IDLE0 starved.
- **Reproduced, 2026-12-02** (the owner: "make sure both are legit, and can be reproduced"). The Pico W (RP2040, its firmware's charge code the same as the ESP32's) and the ESP32, each on the simulated scale, live, nothing stored; `stats`' `charge_reading_us` (most/mean) since the start:
  - **A reading's work, a sane powder's first throw** (AR2208,gr, coarse kp 0.025 and fine kp 2, no weight a turn; auto-tune on; the scale at 20 a second, the A&D's rate): the Pico W **66,114/2,429 us**, the ESP32 **55,713/9,110 us**, both past the 50 ms between readings. Both throws landed 30.000, in 13.1 s and 10.2 s. The Pico W's FreeRTOS heap went down to 16 KB.
  - **A throw that cannot reach, with the fit** (the chosen load pointed at NewProfile4 or 7, every gain 0; auto-tune on; the scale at 10 a second; `charge 30`): on both, "the tuner begins afresh from kp 0.0000", the coarse tube at 0.08 to 0.10 rev/s and the fine at 0.010, to some 25 or 26 in 90 s; then the coarse stops and the fine creeps on alone, 0.165 every 30 s on the Pico W (some ten minutes more for the last 3). By then a reading's work had grown to **394,025/48,383 us on the Pico W** and **298,055/46,142 us on the ESP32**, four times the interval. On the ESP32 ESP-IDF's watchdog reported IDLE0 starved every 5 s (the job task on core 0) and the console answered nothing for 73 s, then everything it had queued at once; the web answered all 92 reads, every 2 s, through it. On the Pico W the console answered within 50 ms throughout: the other core served it. The charge was stopped from the console on both.
  - **A throw that cannot reach, without the fit** (the Pico W, NewProfile4, auto-tune off): the charge was taken, the tubes at the floor's speeds (coarse 0.100, fine 0.010), the weight up some 6 every 15 s: some ten minutes for 30. No reading's work grew; the unit answered throughout. After it each motor showed one late feed (`underruns=1`), not followed.
  - **To reproduce** (the workaround: the auto-tuner switched on live): `setting charge_profiles/<the chosen load> powder_profile=7`, `setting settings/charge auto_tune=true`, `sim on`, `charge 30`, `stats` after 90 s; then `charge stop` and each `revert`. The chosen load is the one `screen charge` names (the console's `charge` uses it).
  - **Corrected:** ADR-007's bench session first set the Pico 2 W's 468 us against the ESP32's 56,694 and read the gap as the fit's doubles in software. The Pico 2 W's run had no fit: its controller has the auto-tuner off, so no room was borrowed. Like for like, the Pico W is as slow as the ESP32. The Pico 2 W is not measured with the fit.

## What we do (to settle)

**Gate 1: measured first, on the three boards.** The worst reading's work of an uncalibrated powder's first throw (the set-up above, live, nothing stored) on the Pico W, the Pico 2 W and the ESP32, on the simulated scale and on the A&D; and the web read through it. What gate 2 must reach is set from this, not guessed. **Closed 2026-12-02** ([progress](progress.md), "Closed"): the three boards on the simulated scale and the ESP32 on the A&D; the Pico W's web not read, at the owner's word.

**Gate 2: a reading's work bounded** (approved 2026-12-02). **The bound: 10 ms** at most for a reading's work, on every board, the Pico W the one that must pass; a number of its own, not a share of any scale's interval. **Judged** on a zero-gain throw of 3 minutes after the quiet (`charge 4` on a zero-gain load, the auto-tuner on), and on a sane powder's first throw, each at a fast scale's rate (20 a second, the A&D's) and a slow one's (2 and 1 a second, on the simulated scale): the bound held at every rate, and the 1 ms loop's tick never held longer than the bound. Three ways, each judged on the units and by `tests/step2_sim.py`:
- **a. The same answers, less work** (recommended first): the fit's per-parcel lag and time worked out once a round rather than in the search, and the search walked in order where the parcels' order allows. The controller's results unchanged, so `step2.py` and its studies stand.
- **b. The fit less often:** every few readings, or no more once its value has settled. Its results change; `step2.py` changed alike and its studies looked at again.
- **c. The loop gives way:** at least a tick's block each iteration, whatever it owes. Others then always get time; on its own it does not keep the charge up with its scale.

**Gate 3: a throw that cannot reach, told at its start. Waived** (the owner, 2026-12-04): not built. A charge refused, with its reason on the screen and in the API, when its powder cannot turn a tube as it is configured (every gain 0, or a top speed of 0); or a throw's longest time, past which it ends with a reason. Which one, and whether the tuner is meant to start from zero gains, is the owner's word.

## How the unit shows it works

- On each board: a charge on NewProfile4 as a fresh unit has it, told at its start (gate 3, waived); an uncalibrated powder's first throw on the A&D with every reading's work under the scale's interval (`stats`, `charge_reading_us`), the web read through it with nothing missed.
- `charge_cycle` and a soak with `--load`; `tests/step2_sim.py` passes.

## Not in this ADR

- The auto-tuner (AGENTS.md).
- Where the ESP32 runs its tasks: ADR-007's gate 7.
- The console's replies waiting through a charge that has fallen behind (seen on the ESP32): looked at again once gate 2 keeps the charge from falling behind.

## Still to settle

Approved with these open: each is settled with the owner before its gate starts, from gate 1's measurements.

- **Gate 2's way:** settled 2026-12-02: a first, measured on the Pico W; b only if a is not enough, brought back to the owner before it is built. A b would take the fit off the reading altogether, on a period of the controller's own, as the owner's note asks. c alongside, cheap.
- **Gate 3's way:** not settled: the gate was waived (the owner, 2026-12-04). It was: refused at the start (recommended: the person is told why, nothing turns), or a throw's longest time. And whether a charge from zero gains is meant to be the tuner's to start.
