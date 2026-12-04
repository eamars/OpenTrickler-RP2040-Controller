# ADR-022: progress

## The gate, 2026-12-04

Branch `adr022_gate1`, from main (`dfb60f35`). Built at the owner's word ("Yes, build ADR-022"), before the v2.0 formal release's review, while ADR-020 waited for the owner's test of a real gate: the one ADR open at a time set aside by that word, the two branches apart (each from main).

**Built:**
- **`precharge_delay_ms`** in `settings/charge`'s Precharge group, between Precharge and Precharge time: an integer, ms, 0 to 2,000, 500 by default, applied now. The web's form shows it from the schema; the screen does not (ADR-010's place for the precharge).
- **The precharge waits for it** in place of the fixed 500 ms, and the console says the wait made, measured from the gate's close returning to the coarse trickler's start: `Charge: precharge after <ms> ms`. Only with the precharge on and a gate enabled, as before.
- **The release notes** (`docs/releases/next.md`), crediting issue #45; api_v1.md's charge table.
- **The stand-in's recording** given the field as the unit describes it, and its value in the resource's reply and the export.

**The record** (`eeprom_charge_mode_data_t`): `precharge_delay_ms`, a `uint32_t`, appended at byte 80, past `forecast` (76) and its tail padding (77 to 79): the record 84 bytes, on both Pico images (`release_records.py --elf`: v2.0.0's 21 fields where they lay, one appended; v1.21's 52 bytes read field by field as before). A record of 80 bytes (v2.0.0, v2.0.1) is found at that size and stored at 84 with the default; v1.21's through its layout, the same. No enum, nothing inserted.

**Checked:**
- built for the three boards; `host_test.py` VERDICT PASS, with two cases added: v1.21's record and a v2.0.1 record of 80 bytes (its fields set apart from the defaults) each read with every field kept and the delay 500, stored at 84; `release_records.py --elf` and `module_graph.py` VERDICT PASS. The Pico W's RAM 99.71 % on main with it.
- **The Pico W** (no gate fitted; the gate and the precharge turned on live, never stored; the precharge's time 200 ms, some 0.4 turn, within the cup check's margin): flashed; its settings the same but the new field, 500, read from its record of 80 bytes. `charge_cycle` at four delays, each VERDICT PASS, each wait exactly the setting: `precharge after 500 ms`, `0 ms`, `1200 ms`, `2000 ms`. 2,001 refused (`out_of_range`, "above the most, 2000"); the settings put back by their reverts. `settings_roundtrip`, `api_check` VERDICT PASS; `menu_tour` the same as before (the two pages that differ by the unit's load). On the stand-in, Settings › Charge shows Precharge delay, 500 ms, with its line.

**Left:** the real gate's check ("How the unit shows it works": the fall with the delay at 0 against the default, powder in the hopper). The bench's only gate is the ESP32's, set up by ADR-020's walk, which is not on main yet: so after ADR-020 is merged, with this branch brought up to main, or waived by the owner, the issue's author asked to try the release.
