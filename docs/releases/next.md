# For the next release's notes

What a change since the last release asks its notes to say, written when the change is made. Step 1 of a release (README) carries each item into its notes and empties this list.

- **"Lift the cup" comes once the throw is judged** (from [issue #170](https://github.com/eamars/OpenTrickler-RP2040-Controller/issues/170)). The unit asked for the cup a second or more before it had read the result, and a cup lifted then was judged under. It now says "Charging" until the scale has settled and the result is read, and only then asks for the cup, with the result beside it. The web page no longer shows the last throw's result meanwhile. A stop asked while the scale settles is taken at once: the throw ends with no result.
- **The display's backlight can follow the charge's status** (from issue #170): Settings › Charge › Backlight follows status, on the web. The backlight then takes the LEDs' colour through a charge, to be seen from across the bench. Off until you turn it on.
- For programs using the API: `charging` now holds until the throw's verdict, so `waiting_for_cup_removal` always comes with that throw's result in `last`; `settings/charge` has `backlight_follows_status`.
