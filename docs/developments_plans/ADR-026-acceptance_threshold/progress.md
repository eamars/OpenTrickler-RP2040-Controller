# ADR-026: progress

## The gate, 2026-12-30

Approved by the owner on 2026-12-30 ("Approve"). Branch `adr026_gate1`, from main (`a3c32b03`). Built, and proven on the PC and on two units.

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

## Proven on the units

2026-12-30, on the bench's Pico W and the ESP32-S3-Pico, the hopper empty by the owner's word and neither real scale sending; every weight is the simulated scale's.

- **The update from v2.1.5:** the fine stop stored at 0.05 (Pico W) and 0.04 (ESP32) on v2.1.5, then this build: the record read, stored at 92 bytes, the acceptance 0.05 and 0.04. The fine stop then stored at 0.03 and a restart: the acceptance not moved.
- **The verdict table,** both units, the README's rows and five more (a third decimal rounded as shown, an acceptance of 0.025 and of 0): each as expected, each throw's record with its own thresholds.
- **The stop,** target 10, fine stop 0.04: still charging after 3.5 s at 9.95, ended at 9.96.
- **The tuner,** both units, read from the console: afresh at the first throw after the acceptance changed; not after the fine stop changed, nor with nothing changed. (The script's own count of those lines raced the log's writing and said otherwise; each run's log has the lines in order.)
- **The usual proof,** `VERDICT PASS` on both: `charge_cycle`, `reach`, `tuning_check`, `settings_roundtrip`, `api_check`. `menu_tour`: Settings › Charge differs by the new row, its picture saved for both boards. The other pages that differ show the unit's own values, not this change: the load and the powder chosen, the target, the servo gate's settings and its set-up rows.
- **A record that does not read,** the Pico W on `-DRC_TEST_RECORD_DAMAGED=ON`: it ran on 0.03 and 0.03, `saved` false, the chip left as it was; the real build after it read the stored values.
- **The guide,** a Haiku agent in an empty folder given the address and "my throws keep landing over, by about the same bit each time": it read the guide, asked before it poured, moved `fine_stop_threshold` to the median `fall`, saw the throws still over, put it back and named the guide's next step, the fine tube's speed. It did not touch the acceptance and stored nothing. The guide is unchanged after it.

The units' settings were put back as copied before, their acceptance at 0.03; both are left on this build.

**Found, not of this change:** `sim lag` takes its buffer from the heap and does not clear it, so the first throw after it can weigh anything (1.9e31 on the ESP32). It is the bench's own command, since ADR-016.

## Closed, 2026-12-30

Closed in its branch before its PR. Left for the PR's review and after:

- **The owner's try,** the LEDs' colour among it: it follows the same verdict in the code and was not watched.
- **Real powder:** how well a unit groups with a given pair is not shown by any of this.
