# ADR-019: progress

## Gate 1: the reader owns the line, and the zero is sent in a quiet

Approved 2026-12-03 ("Yes you shall start working on the ADR-019"). The bench: the Pico W on its own controller, on v2.0.1, with the owner's G&G JJ223BF read since that day (its controller's jumper set by the owner; C3 = 6, C4 = 33, 9600 8N1). The JJ223BF is a reference, not the JJ100B most users have: no figure of it is built in (the owner).

**How a dropped command is counted, hands-free.** A zero is seen only when the pan reads off zero before it, which takes a hand at the pan for each one. The G&G's unit command (`!s`) changes the unit in every frame it sends after it (its last three characters before CR LF: " GN" on the bench), so the unit sees by itself whether each command was taken. So the reproduction counts `!s` taken and dropped, 50 with the poll running and 50 with it stopped; the zero itself is checked with the owner's hand at the end. The scale's unit is put back to GN after.

What the reproduction needs, built first: the console's `scale ask off|on` (the reader's poll stopped and started again, never stored) and `scale send <text>` (one command to the scale, CR LF added), and `rc_run.py`'s count.

**The tools, built 2026-12-03** (`adr019_gate1`): the console's `scale ask on|off` and `scale send <command>` (`remote_control.c`; the reader's switch in `scale_reader.c`, given by `scale.h`), and `rc_run.py scale_commands [--count n] [--scale-command c]`. Flashed by the probe onto the Pico W (2.0.1-5-dirty). The JJ223BF's `!s` steps its unit around GN, ozt, ct, mg, g, oz, dwt and back to GN, each step seen in the next frame.

**First count, 21:00, 50 `!s` each way:**
- **Asked** (the poll at 250 ms, each `!s` at a random point of it): **50 taken, 0 dropped.**
- **In a quiet** (the poll stopped, 0.6 s before the command and after it, then one `!p`): the first 18 taken; then at the 19th the scale's frames read `--C.AL--`, then `C--.---F`, then `C--.---H oz` for the rest: 21 taken and 29 "dropped", all of them in that state. The scale was still sending `C--.---H oz` a minute later, read as no number. Whether the scale began its calibration by itself or by a hand at it is the owner's to say; the run sent only `!s` and `!p`.
- So on this scale and this command, asking every 250 ms dropped nothing. The zero (`!t`) is not yet counted.

**Second count, 21:03, 50 `!s` each way:** asked, **50 taken, 0 dropped**; in a quiet, 36 taken and 14 not, the scale again going into its calibration part-way (`C-----F  mg`, then `C-----H`), 41 s into the quiet (the first count: 23 s). **The owner: "I didn't touch it"; the JJ223BF calibrates itself and "may enter the calibration at any time. You don't need any special design around it as this unit is not recommended due to the very long measurement lag."** So nothing is built for it.

**What the two counts say:** 100 of 100 `!s` taken while the reader asked every 250 ms; every `!s` sent in a quiet before the scale's own calibration taken (18 and the rest of the second's before it). The owner's account, commands dropped while the scale is asked, is not shown on this scale with this command. Seen, not designed for: both calibrations began in a quiet, none in some 220 s asked.

**The zero, with the owner's 50 g on the pan, 21:14 to 21:19** (the owner: "I don't think your previous test is actually testing the real stuff"; the unit command, `!s`, is not what fails):
- **The scale's own tare key while the reader asks every 250 ms: not taken,** twice (the owner: "it beeped but nothing happens"; then with the weight off, "tare is not responding").
- **The scale's own tare key with the asks stopped (`scale ask off`): taken** (the owner: "display went to 0. The tare is responsive now"); the reading 0.00 when the asks began again.
- **The unit's zero (`!t`) while the reader asks: taken, twice of twice:** 771.56 to 0.00 in 0.22 s; -771.58 to 0.00 in 5.1 s.

So on this scale the asks block the scale's keys, the tare among them, and not the zero the unit sends. Two serial zeros are few; none was lost.
