# For the next release's notes

What a change since the last release asks its notes to say, written when the change is made. Step 1 of a release (README) carries each item into its notes and empties this list.

- **The hotspot's password is `opentrickler` again, on every unit** (ADR-021). The v2.0 beta gave each unit a password of its own, shown only on its screen, so a unit without a screen could not be set up. The screen is optional: join the hotspot `opentrickler-XXXX` with `opentrickler` from a phone or a computer, and the set-up opens. Anyone near a unit on its own hotspot who knows the password can use it, as with v1.
- **The wait before the precharge can be set** (ADR-022, from [issue #45 of eamars/OpenTrickler](https://github.com/eamars/OpenTrickler/issues/45)). With the precharge on, the unit waited a fixed 500 ms after closing the servo gate before the coarse trickler ran, and a slow servo or a heavy gate could still be closing: powder got past it and the throw just finished was overcharged. Settings › Charge › Precharge delay, on the web or the API (`settings/charge` `precharge_delay_ms`), 0 to 2,000 ms. Every unit keeps 500 ms until it is changed.
