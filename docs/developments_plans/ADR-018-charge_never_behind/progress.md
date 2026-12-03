# ADR-018: progress

## Gate 1: measured first, on the three boards

Approved 2026-12-02 ("Approve ADR-018, start gate 1 on the Pico 2 W"). Measured before the approval (the README, "Reproduced"): the Pico W and the ESP32 on the simulated scale.

### The three boards side by side (2026-12-02)

Each on the simulated scale, live, nothing stored; `charge_reading_us` from `stats`, most/mean in us, counted since the start. Every firmware with the same charge code (`git diff` of `src/services`, `src/common`, `src/drivers` and `src/platform/rp2` between them: the Wi-Fi's LED alone).

| | Pico W (RP2040) | Pico 2 W (RP2350) | ESP32-S3-Pico |
|---|---|---|---|
| A sane powder's first throw: AR2208,gr (coarse kp 0.025, fine kp 2, no weight a turn), auto-tune on, the scale at 20 a second (50 ms) | 66,114 / 2,429; 30.000 in 13.1 s | **31,472 / 4,741**; 30.000 in 10.24 s | 55,713 / 9,110; 30.000 in 10.2 s |
| A throw that cannot reach: every gain 0 (NewProfile4 or 7), auto-tune on, the scale at 10 a second (100 ms), `charge 30` stopped after some 3 minutes | 394,025 / 48,383 | **138,472 / 26,441** | 298,055 / 46,142 |
| The console through the zero-gain throw | answered within 50 ms | answered within 35 ms | silent 73 s; IDLE0 starved |
| The FreeRTOS heap's least through it | 16,016 bytes | 47,488 | 57,844 |

- **Every board falls behind on the zero-gain throw:** the Pico 2 W too, at 1.4 times the scale's interval. Its sane first throw stays under the A&D's 48 ms, at two thirds of it; the Pico W's and the ESP32's do not.
- **The zero-gain throw runs the same on each:** on the Pico 2 W the weight read 8.875, 18.662 and 25.088 at 30 s steps, as on the ESP32; the coarse tube at 0.080 rev/s to about 25, then the fine alone at 0.010, 0.165 every 30 s.
- **The Pico 2 W's motors** fed on time through it (`motor`: no late feed on either). The Pico W's one late feed on each, after its run without the fit, was not seen again.
- **The Pico 2 W's bench** (the owner, 2026-12-02): a new controller board with its motor drivers alone, no hopper and no scale, the unit on its own hotspot, which the PC does not reach. Its settings: Load 1 on AR2208,gr with no target stored, the auto-tuner and the forecast off, `coarse_stop_gate_ratio` 0 (the ESP32's controller has 0.5). Each run's changes were live and put back by their reverts; the powders were read unchanged and stored after.

### The A&D, on the ESP32 (2026-12-02)

The A&D FX-300i on the ESP32's controller, its hopper empty (the owner), Load 1 as stored (NewProfile7, every gain 0, the auto-tuner on); the unit restarted before each run, so `stats` counts that run alone. The scale's interval, as the charge found it: 48 ms.

- **The fit's work grows only after the quiet,** the coarse tube's stop (`charge_controller.c`: before it only the parcels the air may need are kept, from it every one). So a throw whose weight never nears its target never grows it: `charge 30` on the empty hopper, the coarse tube at 0.080 rev/s for 140 s, the weight 0, took 4,570 us at most (1,250 mean).
- **The workaround: a target within the coarse stop's 5,** so the coarse tube never turns and the quiet comes at once. `charge 4`, the fine tube alone at 0.010 rev/s for 150 s, the weight 0: a reading's work **177,416 us at most after 20 s, 212,165 at most by 50 s**, 4.4 times the A&D's interval; its mean 29,287 at 20 s and 76,837 at 50 s, then falling (43,013, 30,503, 24,607 at 80, 110 and 140 s): the heavy readings came in the first minute of the fine tube, the most not passed after. Not studied here why (the room's 2,048 parcels fill in 20 s of the fine tube): gate 2's.
- **What it did:** ESP-IDF's watchdog reported IDLE0 starved 7 times, every 5 s from 21 to 51 s into the throw (the job task on core 0, once the Wi-Fi's task). The console answered each command on time, its commands 30 s apart; why it did here and was silent 73 s through the simulated scale's zero-gain throw is not studied. The web answered all 82 reads, every 2 s, the slowest in 115 ms, the median 65. The fine tube fed on time (no late feed). The charge stopped from the console; the cup read 0.0 before and after.
- **So the A&D's frames change nothing:** the cost is the fit's, on the fine tube's time after the quiet, whatever the scale. A charge on the real scale with powder in the hopper was not run: the empty hopper with the workaround reaches the same work.

### Closed

Gate 1 closed 2026-12-02 at the owner's word ("Yes, close gate 1"), without the web read through a throw on the Pico W: its address was not found that day, and its console answered within 50 ms through its worst throw, its other core serving it. The ESP32's web answered every read through both its throws; the Pico 2 W's is on its own hotspot.

**What it found:**
- Every board falls behind its scale on a throw long after the quiet: the Pico W 394 ms a reading, the ESP32 298 (simulated) and 212 (the A&D), the Pico 2 W 138. On a sane powder's first throw only the Pico 2 W stays under the A&D's 48 ms (31 ms).
- The work is the fit's, on the fine tube's time after the quiet, whatever the scale sends.
- Only the ESP32 is held by it (its watchdog, and once its console for 73 s); the Picos' other core keeps their console.

**What gate 2 must reach, proposed** (the agent's, for the owner's word before gate 2 starts): a reading's work at most **10 ms** on every board, a fifth of the A&D's interval, through a zero-gain throw of 3 minutes after the quiet (`charge 4` on the stored zero-gain load, the auto-tuner on); the Pico W, the slowest, the one that must pass. Just under the interval would leave the Pico W no margin against a faster scale or a longer throw.

## Gate 2: a reading's work bounded

Approved 2026-12-02 with the 10 ms and way a, and the owner's note: the tests do not assume the fastest scale, a slow scale is supported, the controller's period is not tied to the scale's (the README's gate 2 says how it is judged).

**Where the work is** (read in the code, `charge_controller.c`): `fit()` runs on each reading while no weight a turn is carried, 4 rounds, each over every parcel kept since the quiet (up to 2,048, 20 s of the fine tube) with its lag worked out (`lag_at`) and a binary search among the readings kept (up to 512), each step adding the start's time in doubles. It runs until the room fills (`fit_cut`), so the worst is some 20 s after the quiet. `choose()` then walks every parcel again for the air. Neither depends on the scale's rate but through the readings kept (the search's depth, the rounds' sums).

**Way a measured, and short** (the Pico W, 2026-12-02). A throwaway timing in the console (never committed; the unit flashed back to main's 2.0.0-37 after): the fit's 4 rounds over 2,048 parcels and 400 readings, the fine tube's speed swept so the lags span the table, each version giving the same weight a turn (0.807445):

| One reading's fit | Time |
|---|---|
| Today's code | 495 to 510 ms |
| Way a's least with the same answers (the start's time once, the search walked from the last parcel's reading) | 239 to 247 ms |
| The same at `-O2` | 219 to 234 ms |

The rest is each parcel's own time, speed and lag, worked out again in each round in software doubles (the RP2040 has no floating point): keeping them across the rounds would take 32 KB of heap, and the Pico W has some 16 KB free through a charge. So way a, at its least, is some 23 times the 10 ms bound: **way a does not reach the bound** on the Pico W. As the README says, way b goes back to the owner before it is built.

**Way b approved** (the owner, 2026-12-02: "Approve way b"). As built (`charge_controller.c`, `tools/charge_sim/step2.py` alike):
- **The fit on the controller's own clock, never on a reading.** At each boundary, at the first tick at or after it, the controller publishes the fit it began at the boundary before (the throw's own weight a turn, or none) and begins another on what is kept then. Published at the boundary, whatever the board's speed: the answers are the same on every board and in the Python, which works the fit out at the boundary and holds it until the next.
- **The next boundary a tenth of the time since the first reading kept away, at least 0.1 s** (`CHARGE_FIT_LEAST_MS`, `CHARGE_FIT_SHARE`). The fit takes only the parcels that can show from that reading on (one due before it at the slowest lag is shown at no reading the fit counts: the same answers), so its work grows with that time: some 12% of the Pico W's time. A first period of 1 s was tried first and cost the first throw (below); one counted from the coarse tube's quiet was some 0.2 s at the readings' start whatever its floor.
- **Its work in slices on the ticks:** each tick its share of what is left until the boundary. A fit not done at its boundary is finished there and counted (`stats`' `charge_fit_late`).
- **A reading does no more than its PID:** the air is made again only when the weight a turn changed (at most once a boundary); unchanged, it is as the ticks made it at that weight a turn (the same parcels at the same dues in the Python).
- **The same answers, less work** (way a's part, kept): the start's time divided once, the search walked from the last parcel's reading.
- **c alongside:** the charge's loop blocks a tick on each turn even when behind (`xTaskDelayUntil`'s answer), so the tasks below it always get time.

**The twin** (`tests/step2_sim.py`): `VERDICT PASS`, the C and the Python call for call, every stop the same, speeds within 1e-5 rev/s. The product seeds the weight a turn with step 1's, so its throws take the fit seldom; run with the seed off as well (a scratch driver, not kept), the C and the Python differ only where they differed before way b (run on the code before it alike): a zero slope rounded to a hair above 0 by numpy's `polyfit` and to none by the C's sums (an empty hopper), and the C's room cut past 20 s where the Python has none ("bench slow", whose every throw times out).

**The first throw with nothing carried** (the only throw that takes the fit; the forecast on, the product's settings, the owner's AR2209 profile; a scratch study, not kept), the share of throws past the fine threshold over the target, before way b and after:

| Rig, target | 50 seeds: before | a 1 s period | as built |
|---|---|---|---|
| AR2209 night, 10 | 48% | 80% | 50% |
| AR2209 night, 30 | 46% | 88% | 50% |
| AR2209 f2, 10 | 28% | 68% | 30% |
| AR2209 f2, 30 | 28% | 60% | 30% |
| BM2, 10 | 14% | 6% | 10% |
| BM2, 30 | 4% | 6% | 6% |

At 200 seeds on the two night rigs, before and as built: 50.5 and 54.0%, 52.5 and 57.5%, 51.5 and 59.0%, 56.0 and 54.0%; the mean error 0.003 to 0.010 higher, the throw 0.2 to 0.4 s shorter. That is what is left of the weight a turn coming 0.1 to 0.2 s later than the reading it is taken from. Only a powder never calibrated, its first throw after a start, with the forecast on (off by default) takes it. The bench's profile throws end before the fit (none known before way b either).

**On the Pico W** (`stats` after a restart for each run, the chosen load pointed live at NewProfile4, every gain 0, the auto-tuner on, the simulated scale; put back after each):

| Scale's rate | Throw | A reading's work, most / mean | A tick, most | Fits late |
|---|---|---|---|---|
| 20 a second | `charge 4`, the fine tube alone 2.5 min | 3,044 / 204 us | 3,131 us | 0 |
| 1 a second (`sim lag 300`) | `charge 30`, 4 min | 7,788 / 273 us | 5,087 us | 0 |

Before way b the same throws took 394 ms a reading. The heap through a charge 15,896 bytes, 120 less than gate 1's run (the controller's new fields). The fine motor fed late 0 to 3 times a run, as before way b (gate 1's runs on the old firmware): the motors' task (priority 10) is above the job task (6). `charge_cycle` passed (30.000 of 30.000); the menu tour differs on the Charge page and the powders' calibration page alone, the load the unit chose since its baseline (AGENTS.md, 2026-11-30). (At 1 a second with `charge 4` the coarse tube's turns between two readings poured past the target at once, and the simulated scale snaps within 0.1 of it with no lag: that throw ended before the fit, a run of the simulation, not the controller.)

**On the ESP32** (its stored Load 1, NewProfile7, the auto-tuner on; a restart before each), the two throws that held it at gate 1:

| Throw | A reading's work, most / mean | A tick, most | The watchdog | The console | The web |
|---|---|---|---|---|---|
| `charge 4` on the A&D, empty hopper, 2.5 min | 1,645 / 97 us (gate 1: 212,165) | 6,213 us | never | each command on time | 78 reads, the slowest 108 ms |
| `charge 30` on the simulated scale, 3.3 min | 1,891 / 104 us (gate 1: 298,055) | 3,648 us | never | each command on time (gate 1: 73 s silent) | 104 reads, the slowest 107 ms |

The ESP32's tick reached 4,599 us before way b as well (gate 1), its other tasks taking the core in the middle of the time taken. The Pico 2 W was not run: the change is the control loop's alone, nothing the boards differ in (AGENTS.md), and the Pico W, the slowest, and the ESP32, the one it held, are proven.

## Closed

**Closed 2026-12-04 with gate 3 waived** (the owner: "Can you also close the other open ADR with gate 3 waived?"). Gates 1 and 2 are built; gate 2 merged by #155.

**What the ADR wanted, and where it stands:**
- **A charge never holds the unit:** done by gate 2. On the Pico W and the ESP32, the two throws that held them at gate 1 now take at most 7.8 ms a reading (gate 1: 394 and 298 ms). The console, the web and the stop answered throughout, and the ESP32's watchdog never fired.
- **A reading's work within a bound of its own,** whatever the scale's rate: done by gate 2. The bound of 10 ms held at 20 readings a second and at 1, and the fit runs on the controller's own clock.
- **A throw that cannot reach its target, told at its start:** not built (gate 3, waived). A powder with every gain 0 still creeps at the tubes' least speeds, some ten minutes for 30 (gate 1's "Reproduced"), until the person stops it. It no longer holds the unit while it does. Whether a charge from zero gains is the tuner's to start was not settled. If it is wanted later, it is an ADR of its own.

**Not run:** the Pico 2 W with gate 2 (the change is the control loop's alone, AGENTS.md); the soak with `--load` that "How the unit shows it works" names.
