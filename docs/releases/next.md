# For the next release's notes

What a change since the last release asks its notes to say, written when the change is made. Step 1 of a release (README) carries each item into its notes and empties this list.

- **The unit rests when no one uses it** (ADR-019, from issue #153). After a time with no press, no write over the network and no job (Settings › Display › Dim when idle, 5 minutes by default, 0 never), the LEDs fade out and a G&G scale is no longer asked for its weight, so its own keys (its tare, its calibration) work again. The first turn or press of a resting unit only wakes it. A scale that sends by itself is left as it is.
- **The web page's Zero works while a throw waits for zero** (ADR-019): a scale whose zero crept no longer holds a charge until someone zeroes it at the unit. While a throw pours, or the unit waits for the cup, Zero stays off.
- **The hotspot's password is `opentrickler` again, on every unit** (ADR-021). The v2.0 beta gave each unit a password of its own, shown only on its screen, so a unit without a screen could not be set up. The screen is optional: join the hotspot `opentrickler-XXXX` with `opentrickler` from a phone or a computer, and the set-up opens. Anyone near a unit on its own hotspot who knows the password can use it, as with v1.
