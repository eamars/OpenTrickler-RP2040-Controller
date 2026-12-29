# ADR-025: progress

## The gate, 2026-12-29

Branch `adr025_gate1`, from main (`8b5b132b`). Built and proven the day it was drafted, the hopper empty, every charge on the simulated scale.

**Built:**
- **The verdict before the cup** (`charge_mode.c`): `charge_mode_wait_to_settle()` waits as long as before, looking every 20 ms for a stop and a driver's fault; `charge_mode_give_verdict()` judges the throw as before, ends it, and only then sets the state to the cup's removal. Both at the end of `charge_mode_wait_for_complete()`. `charge_mode_wait_for_cup_removal()` only waits for the cup.
- **`backlight_follows_status`** in `settings/charge`'s Colours, off by default. One function, `charge_mode_show_status()`, colours a status in place of seven calls, and picks the backlight's colour.
- **`record.py`** takes the motors' stop from the speeds (`stop_index()`), and still reads a firmware from before this one.
- **The words:** the schema's `charging` and `colour_under` (which the pour shows too), api_v1.md, `docs/releases/next.md`, the stand-in's recording.

**The record** (`eeprom_charge_mode_data_t`): `backlight_follows_status`, a `bool`, appended at byte 84, past `precharge_delay_ms` (80 to 83): the record 88 bytes, three of them padding after it (85 to 87), where the next field must not start. Every earlier field where it lay (`release_records.py --elf`, both Pico images). The ESP32's own record, stored by v2.1.3 at 84 bytes, was read with every field kept and the switch off.

## Proven

**On the PC:** the three boards build (the Pico W's flash 980.2 KB of 1,016); `host_test.py` with charge records of v1.21, v2.0.x and v2.1.x, and the switch stored on; `release_records.py --elf`; `module_graph.py`; `stop_index()` on made-up samples of both firmwares, a pause, a precharge and a missed reading; the switch seen on the stand-in's Charge page.

**On the ESP32-S3-Pico** (`logs/adr025/`, this PC only; 10 a throw):

| | v2.1.3 | Now |
|---|---|---|
| "Lift the cup" against the verdict, three throws | 1.47 to 1.50 s before it | with it, in all three |
| `last` beside "lift the cup" | the throw before's, "good" from the second throw on | this throw's |
| A stop asked in the wait (`settle_ms` 6,500) | acted on after 7.4 s, the throw "under" at -150 | idle by 0.14 s after, the throw ended `stopped`, no verdict |
| A driver's fault in the wait (`tmc fine fault hot`) | not run | `fault`, the throw ended `driver_fault`, no verdict; the next charge ran |

The time shown stands still through the wait, and the verdicts and weights are the same as before (good, 10.000).

**The backlight**, from a test build that logged each colour sent (not kept in the tree): switch off, white at every status, as before; switch on, the LEDs' colour at each: blue, yellow, green, blue, and white again at the charge's end. "Under" and "over" go through the same function; neither came up in these charges.

**The usual proof:** `charge_cycle`, `settings_roundtrip` (the switch in it) and `api_check` (against the local update server) `VERDICT PASS`. **`menu_tour` ended `VERDICT FAIL` on two pages, neither by this change:** Charge (a target of 30 set, "not set" in the baseline) and Servo gate (on, off in the baseline). Both are the same, byte for byte, as this unit's own tour of 2026-12-04 22:03, before the change. The baseline is the Pico 2 W's and was left as it is.

The unit's settings at the end are those copied before the first flash, but for the new switch, off. One unit, as the change is the application layer's; the Pico W was not flashed.

## Closed

Built 2026-12-29: nothing left. The owner's look at the backlight, the README's last section: "Looks good".
