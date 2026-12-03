# ADR-019: progress

## Gate 1: the reader owns the line, and the zero is sent in a quiet

Approved 2026-12-03 ("Yes you shall start working on the ADR-019"). The bench: the Pico W on its own controller, on v2.0.1, with the owner's G&G JJ223BF read since that day (its controller's jumper set by the owner; C3 = 6, C4 = 33, 9600 8N1). The JJ223BF is a reference, not the JJ100B most users have: no figure of it is built in (the owner).

**How a dropped command is counted, hands-free.** A zero is seen only when the pan reads off zero before it, which takes a hand at the pan for each one. The G&G's unit command (`!s`) changes the unit in every frame it sends after it (its last three characters before CR LF: " GN" on the bench), so the unit sees by itself whether each command was taken. So the reproduction counts `!s` taken and dropped, 50 with the poll running and 50 with it stopped; the zero itself is checked with the owner's hand at the end. The scale's unit is put back to GN after.

What the reproduction needs, built first: the console's `scale ask off|on` (the reader's poll stopped and started again, never stored) and `scale send <text>` (one command to the scale, CR LF added), and `rc_run.py`'s count.
