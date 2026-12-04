# ADR-020: the owner's test of a real gate

For the ESP32-S3-Pico in the Pico 2 W's controller, which has the gate fitted (2026-12-04). It runs `2.0.1-65` (`7301d73c`): this ADR's branch merged locally with ADR-022's (the precharge's wait), the two PRs' code together, flashed and checked that afternoon with the gate off. After row 12, ADR-022's own rows: `docs/developments_plans/ADR-022-precharge_delay/sign_off.md`. Each line is one thing to see, and what passes. Whatever goes wrong, Back (or Cancel, or Stop) lets both servos go at once.

**Result, 2026-12-04:** signed off by the owner ("I have tested the servo gate calibration function and I'm happy with the change"), no finding, on `2.0.1-73` (the release review's image). Row 12 not run ([progress](progress.md)).

## Before it starts: what the unit will do with the ends it has

That controller stores the default ends: shutter 0 closed 63.6 %, open 27.3 %; shutter 1 the other way round. Both middles are **45.5 %** of the servo's travel (a 1.40 ms pulse). So:

- **The first pulse of the check or the walk puts both servos at 45.5 %**, at the servo's own speed. If the gate's real half open lies elsewhere, the shutters jump there when Continue is pressed. Back lets go at once.
- **Until the walk has stored real ends, nothing else should move the gate:** the Shutters row (Open, Close) and the web's Open, Close and How open move it to the stored ends; so do editing an end row in Settings, a charge, and a purge (it opens the gate). Each of those is a full move to ends nobody has checked.
- Turning Fitted on moves nothing.

## The test

| # | Do | Passes when |
|---|---|---|
| 1 | Settings › Servo gate: Servo gate (Fitted) On | Nothing moves. Set up and Check plugs appear |
| 2 | Check plugs. Set the gate half open by hand, Continue | The shutters may jump once to 45.5 % (above). Then both move slowly, about 1 s, a little toward closed (to 50.0 % and 40.9 %: some 4.5 % of travel each, far from either end), stop half a second, and go limp and silent |
| 3 | "Which way?": answer what you saw | Both closed: "The plugs match", Done. Both opened: "The plugs are swapped", Swap: the four ends exchanged and stored, then the check again from step 2, now Both closed. Not both the same: Set up goes on into the walk (step 4) |
| 4 | Set up. Gate half open by hand, Continue | The first pulse at the middle, as in step 2 |
| 5 | Each of the four ends: turn the knob a detent (0.5 %) at a time until that shutter just closes, or is fully open; Keep | Only that shutter moves, the other still. No hum at the end kept (a hum is the servo pushing against its stop: back a detent) |
| 6 | Speeds: Try it; change a speed if you like; Try it again; Save | The gate opens and closes three times between the ends just found, at the speeds shown; Save stores; the page shows the four ends |
| 7 | Shutters: Open, then Close | The gate moves between the ends found, at its speeds. **Half a second after it stops, the servos are silent** (your ear; the console says "Servo gate: pulses off, the servos let go"). The next Open starts where it was, no jump |
| 8 | Power off, exchange the two servo plugs, power on, Check plugs | Both opened; Swap; the check again: Both closed |
| 9 | Power off, put the plugs back, power on, Check plugs | Both opened; Swap; Both closed. The ends are back as step 6 stored them |
| 10 | On the phone, Settings › Servo gate › Set up by watching | The slider moves one shutter, following the finger at 25 % a second, never a snap; Cancel asks "Discard what you set?"; Discard puts the ends back as found |
| 11 | A restart | The ends as stored; nothing moves at the start. The first Open or Close after it goes at the servo's own speed: there is no pulse held to ramp from (as before this ADR) |
| 12 | Your word: Claude runs `charge_cycle` with the gate | A simulated charge passes; the gate closes at the coarse stop as set. The hopper as you say |

Not part of this test: a gate on a Pico (the one-shutter move and the let-go are calls both chips have; proven on the ESP32 alone, ADR-020's "How the unit shows it works").

## What to tell Claude

Each row's number, and what you saw where it did not pass: a jump (which step, how far), a hum (which end), the answer you gave at "Which way?". Claude can watch the ESP32's console through the test, if you say so first.
