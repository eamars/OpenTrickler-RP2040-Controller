# ADR-026: progress

## The gate, 2026-12-30

Approved by the owner on 2026-12-30 ("Approve"). Branch `adr026_gate1`, from main (`a3c32b03`). Built and proven on the PC; the unit's runs wait for the owner's word that the bench is ready.

**Built:**
- **`charge_verdict.c`** in `charge_control`: the verdict, in whole steps of the decimals shown, and the tolerance that makes the tuner's own "less than" count as the verdict does.
- **`charge_controller.c`:** the reading that ends a throw worked out as it starts (`stop_at`), in thousandths.
- **`charge_mode.c`:** the verdict and the tuner's tolerance from the acceptance threshold; the tuner begun afresh when that tolerance changes, so at a change of Decimal places too, which moves the limit. `charge_tuner.c` is not touched; one comment of its header, which named the fine threshold, is.
- **`acceptance_threshold`** in the record at 88 (92 bytes), in the settings, on the screen under Fine stop, in a throw's record. `charge_mode_set_acceptance()` gives a record that never had one its fine stop threshold.
- **The web's restore,** the assistant's guide, api_v1.md, `docs/releases/next.md`, the stand-in's data, `tuning_check` (the acceptance written live with the others and read back in each record).

**Found while building:** the Pico W's image did not link at first. `rint` brought 352 bytes into its RAM: on the RP2040 the compiler's maths library is placed in RAM, code and all, and that image had 196 bytes of static RAM left. `floor` and `round` are the SDK's own, in flash, and are used instead. The Pico W has 176 bytes left after this change.

## Proven on the PC

- **The three boards build.** Pico W: 1,006,968 bytes of its 1,016 KB slot (96.8%). Pico 2 W: 993,648. ESP32-S3-Pico: 1,499,872 of its 4 MB slot.
- **`host_test.py`:** the charge records of v1.21, v2.0.x, v2.1.3 and v2.1.5 read with every field kept; the acceptance threshold given the record's fine stop threshold from v1.21's and v2.1.5's, once, and not written over by the next start nor by a later version's load. The verdict on the limit and a step past it, both sides, over the targets the digits show, at two and three decimals. The tuner's count against the verdict. The fine tube's stop exactly at its threshold at every target tried, and not a step before.
- **`release_records.py --elf`** on the three boards' images; **`module_graph.py`.**
- **`step2_sim.py`,** the C and its Python twin, both with the new stop: `VERDICT PASS` on each of its five rigs: 2,500 throws stopped at the same tick, the forecast on and off, and the tuner took the same steps from all six starts.
- **The web's restore** on the stand-in, fine stop and acceptance after each: a v2.1.5 file with 0.011 gives 0.011 and 0.011; a file with both, 0.04 and 0.01, as they are; a v1 file's `c6` 0.05 gives both; a file with neither changes neither.

## Left

- **On the unit,** as the README lists: the verdict table, the tuner begun afresh, the update from v2.1.5, the usual proof with the Settings › Charge picture saved.
- **A record that does not read,** on a `-DRC_TEST_RECORD_DAMAGED=ON` build, which damages the charge's record as it is read: the unit runs on 0.03 and stores nothing.
- **The guide's rehearsal.**
