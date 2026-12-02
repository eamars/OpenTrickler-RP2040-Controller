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
