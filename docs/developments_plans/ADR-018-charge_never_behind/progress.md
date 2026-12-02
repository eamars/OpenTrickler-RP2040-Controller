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

### Left for gate 1

- **The A&D:** an uncalibrated powder's first throw with the real scale's readings. The A&D is on the ESP32's controller; the Pico W has a G&G whose serial jumper may be wrong.
- **The web read through it on the Pico W:** its address was not found on 2026-12-02. The ESP32's web answered every read; the Pico 2 W's is on its own hotspot.
- **What gate 2 must reach,** set from these figures and settled with the owner before gate 2 starts.
