# ADR-022: the wait before the precharge, set by the person

Status: **Open** 2026-12-04, its one gate built and proven on the Pico W ([progress](progress.md)), at the owner's word before the v2.0 formal release's review ("Yes, build ADR-022"), while ADR-020 was still open. Left: the real gate's check, after ADR-020 is merged (its walk sets up the bench's only gate), or the owner's waiver; then it closes. Approved 2026-12-04 (the owner: "Approve, 0–2,000 ms"). Written 2026-12-04 at the owner's ask, from [issue #45 of eamars/OpenTrickler](https://github.com/eamars/OpenTrickler/issues/45) (opened 2026-12-03 in the hardware's repository, meant for this one). Read in the code at `3e2c2283` (main) and in the tags.

## What we want

- **The precharge starts only once the servo gate is really closed.** Powder the coarse trickler pours while the gate is still closing falls into the cup on the scale and overcharges the throw just finished.
- **The person sets how long the unit waits,** to suit their servo and gate: a slow servo or a heavy gate needs longer, a fast one less.

## Owner's direction

- 2026-12-04, on the draft: "Approve, 0–2,000 ms".
- 2026-12-04: "I want you to open a new ADR based on https://github.com/eamars/OpenTrickler/issues/45. The author posted the issue in the wrong space. I built a special build for this author before, added 500ms fixed delay before the closure of the the servo gate and the precharge. First i need you to confirm if the feature is already in v2.x. If not, then build an ADR to add an adjustable precharge delay to the system."

## The issue

Issue #45, "Feature Request: Adjustable Pre-Charge Delay": sometimes the precharge starts before the servo gate is fully closed, and the throw is overcharged; a delay the person can set would let the gate close first.

## Why here

A small change to the charge, asked by a user after the v2.0 beta. It touches the charge's record, its settings' table and the precharge's few lines, nothing ADR-020 (the gate's ends) or ADR-021 (the hotspot's password) touch. After them (the owner, 2026-12-04: "Keep it after"): its real proof needs a gate fitted and set up, which ADR-020 gives the bench's only gate.

## What we know

**v2.x has the wait, but fixed at 500 ms:**
- The owner's special build is `1952dfd4` (2026-01-03, "Add a fixed delay before precharge", merged by PR #72): `vTaskDelay(pdMS_TO_TICKS(500))` before the precharge. It is in every tag since v1.16, v2.0.0 and v2.0.1 among them.
- Today it is `charge_mode_wait_for_complete()` (`src/services/charge/charge_mode.c`), at a throw's end:
  1. the gate is closed, `gate_set_ratio(GATE_RATIO_CLOSED, true)`, which returns when the gate's commanded move has ended;
  2. with the precharge on and the gate enabled, a fixed 500 ms wait;
  3. the coarse trickler at `precharge_speed_rps` for `precharge_time_ms`, then stopped;
  4. the cup's removal is waited for, and the throw's verdict read from the scale.
- No setting holds the 500 ms; the API, the web and the screen cannot change it. **The feature asked for is not in v2.x.**

**Why a wait at all:** the gate's "closed" is the end of its command, not of the servo's travel. The servo gate's task (`servo_gate.c`) ramps the commanded position at the stored closing speed (`close_speed_per_s`, 3 full travels a second by default) and signals the move done when the ramp ends; the servo itself follows its command at its own speed, slower under a gate's load, and the firmware has no feedback to tell when it arrives. So only the person, watching their gate, can know how long it takes. A wait in time is the simplest thing that stands for "really closed".

**The precharge's settings** (`settings/charge`, group Precharge, `charge_mode_settings.c`): `precharge_enable`, `precharge_time_ms` (0 to 5,000 ms), `precharge_speed_rps`. They are on the web and the API only; the screen's Settings › Charge shows the decimals alone (ADR-010's `menu_design.md`). The portal's settings form is drawn from the schema: no charge field is named in its pages (`src/web/api/portal`, read 2026-12-04), so a new field shows by itself.

**The charge's record** (`eeprom_charge_mode_data_t`, `charge_mode.h`) is 80 bytes today, as in the v2.0 beta (`tests/release_records.py`, `V200_LAYOUTS`): its last field, `forecast`, at 76, the tail padding 77 to 79. It is append-only from v2.0.0's 64 bytes, and read as v1.21's 52 below that (`charge_mode_layout.c`). A field appended there is read by `load_config` from every earlier record, taking its default.

**The charge task waits through it:** the precharge's `about` already says the RST button is not read while it runs. The wait is the same.

## What we do

**One gate:**
- **A setting, `precharge_delay_ms`**, in the charge's Precharge group, beside its time and speed: "Precharge delay", the wait after the gate's close before the precharge starts, so the servo reaches its end; the RST button is not read meanwhile. An integer in ms, **0 to 2,000, 500 by default**.
- **Appended at the end of the charge's record**, a `uint32_t` (as `precharge_time_ms`), at 80: past the tail padding, the record 84 bytes. Every unit that updates, from v1.21, v2.0.0 or v2.0.1, reads its record and takes the default 500 ms, so **what it does is unchanged until the person changes it**. `release_records.py` and `host_test.py` keep passing; the layout written into the ADR's progress, as AGENTS.md asks.
- **The precharge waits for it** in place of the fixed 500, and prints the wait it made, measured on the unit's clock from the gate's close returning to the coarse trickler's start: `Charge: precharge after <ms> ms`.
- **Only the precharge waits.** With the precharge off, or no gate enabled, a throw's end is as today.
- **The screen is unchanged:** the precharge's settings stay on the web and the API, as ADR-010 placed them. No menu baseline changes.
- **The release notes** (`docs/releases/next.md`): the precharge's delay can be set, and why, crediting issue #45.

## How the unit shows it works

- **On the bench's Pico W** (one unit is enough: the application layer), with the simulated scale and the gate and precharge turned on live, never stored (no gate is fitted; the servo pins drive nothing): `charge_cycle`'s throw at the default, then at 0, 1,200 and 2,000 ms written live, each throw's `Charge: precharge after` within a tick or two of the setting; 2,001 refused by the settings' limits; the settings put back by their reverts. Then `menu_tour --compare`, `settings_roundtrip` and `api_check` pass.
- **A unit updated keeps 500:** the PC's `host_test.py` loads a v2.0.1 and a v1.21 charge record and finds 500 ms, the rest as stored.
- **The real gate, the owner's at the bench:** on the ESP32's controller, its gate set up by ADR-020, powder in the hopper, the precharge on: with the delay at 0 the throw's record (ADR-016, `GET /api/v1/charge/throws`) shows the fall grown by the powder that got past the closing gate; at the default or longer, it does not. Or waived by the owner, with the issue's author asked to try the release.

## Settled with the owner

- **The limits:** 0 to 2,000 ms (2026-12-04: "Approve, 0–2,000 ms"). A hobby servo crosses its travel in some 0.1 to 0.3 s unloaded; 2 s is several times that, and every millisecond more is a slower throw and a longer time the RST button is not read.

## Not in this ADR

- A wait anywhere else the gate moves: at the coarse stop the fine trickler goes on, and a cleanup moves no gate before a motor.
- Sensing the gate's position: the board has no feedback from the servo.
- The precharge's own forecast and count carried to the next throw (ADR-009's gate F.3, on branches never merged into main).
- The gate's speeds and ends: ADR-020.
