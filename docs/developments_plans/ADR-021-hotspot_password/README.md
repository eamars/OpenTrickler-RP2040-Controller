# ADR-021: one known password for the unit's hotspot, so a unit with no screen can be set up

Status: **Draft**, for the owner's approval. Written 2026-12-04 at the owner's ask: "draft another ADR to revert the random password in the AP mode. The original intention was to allow people to commission even without the mini 12864 display, as the display is not mandatory." Read in the code and the documents at `d760bb65` (main), and in v1.21's tag.

## What we want

- **A unit with no screen can be set up.** A person joins the unit's hotspot with a password they can know without the unit's screen, then sets the unit up from a phone or a computer, as v1.21 allowed.
- **The display stays optional,** as the owner has held: everything a unit needs can be done without it.

## Owner's direction

- 2026-12-04: "draft another ADR to revert the random password in the AP mode. The original intention was to allow people to commission even without the mini 12864 display, as the display is not mandatory. I want you to search the doc and code base to make sure my assumption is correct."
- 2026-11-16 (ADR-004, and ADR-008 after it): "No authentication for now: the unit has no password, and a PIN would make the screen mandatory, which some users may not want."
- ADR-016: the web's PIN is a switch, off by default, turned on only at the unit.

## Why here

A change to what a person needs to set a unit up, found after the v2.0 beta. It touches the hotspot's password, the screen's Wi-Fi page and set-up code, the manual and the release notes. Proposed after ADR-020 or before it, at the owner's word: the two touch nothing in common.

## What we know

**The owner's assumption holds.** The display was optional in v1, and v2 made it needed for the set-up, without anyone deciding so:

- **v1.21 had one shared password,** `opentrickler` (`access_point_mode.c`, WPA2). Its manual (`manuals/connect_to_wireless.md` at v1.21) told a person to use the Pico's green LED "if you don't have the mini 12864 display attached", and gave the password: "By default the password is **opentrickler**". v1.21's README headed its use "Use with mini 12864 display", as one way among others.
- **The owner kept the screen optional in v2:** "a PIN would make the screen mandatory, which some users may not want" (2026-11-16, ADR-004 and ADR-008). ADR-016's PIN is off by default for the same reason.
- **ADR-008 (gate 4) gave each unit its own hotspot password,** made from the chip's unique id and "shown only on its screen: being at the unit is then the password" (ADR-008, "A key for each unit's access point"). It was the agent's proposal of 2026-11-18, settled with the rest of gate 1's mock when the owner approved the mock. The cost to a unit with no screen was not raised then. The v2.0 beta's notes say "The shared password `opentrickler` no longer works".
- **Today a unit with no screen cannot be set up.** The password is made in `unit_id.c` (`unit_id_hotspot_key`), and only the screen shows it: the Wi-Fi page and the set-up's code (`menu_nav.c`). The API never gives it (by design, ADR-008), and the console is the developer's (RTT through a debug probe). A screenless unit, new or after a factory reset, is a hotspot no one can join.
- **The manual still promises it:** "The Pico's own green LED shows the Wi-Fi, which helps on a unit with no screen", but then sends the person to the screen for the password.
- **Nothing else found needs the screen.** The set-up runs whole on the phone (ADR-008: "two screens, one process"). A charge started from the web has its own cup dialog. Read in the code, not yet tried on a unit: the panel's SPI writes need no answer and the knob is only read, so the firmware should start with no display (this ADR's proof tries it).
- **What the per-unit password protected** (ADR-008, ADR-016):
  - a unit not yet set up, from anyone in range during its set-up;
  - **a unit kept on its own hotspot** ("Skip: keep the unit's own hotspot", the manual): its whole API, since ADR-016's PIN does not ask a client on the hotspot ("it typed the hotspot's key, shown on the same screen").
  With a known password, anyone in range can join either and write to the unit: start a charge or a purge, change settings, install an update. That is v1.21's exposure, and the trickler pours real powder.
- **The unit's name stays.** Its host name and hotspot name come from the chip's unique id by their own hash (`unit_id_get`), apart from the password's. They are not changed here.
- **Tools that know the password is secret:** `rc_run.py` keeps the set-up's code page out of the menu baselines (`MENU_TOUR_SECRET_PAGES`); `tools/ui_mock/setup_12864.py` draws a made-up per-unit password; `chip_esp32s3.c` chooses the flash's id over the MAC so the password cannot be made from what the air carries.

## What we do (proposed)

**One gate:**
- **The hotspot's password is `opentrickler` again,** on every unit and board, as v1.21's. `unit_id_hotspot_key` goes; the unit's id and name stay as they are.
- **The screen still shows it:** the Wi-Fi page's Password row and the set-up's code, which joins with no typing.
- **The manual** (`connect_to_wireless.md`) gives the password, and a set-up without a screen: the green LED, the hotspot's name `opentrickler-XXXX` in the phone's list, the password, then the page.
- **The release notes** (`docs/releases/next.md`): the hotspot's password is `opentrickler` again, and why.
- **The tools:** the set-up's code page is no longer kept out of the baselines; the mock draws the shared password; the ESP32's comment on the id is brought up to date.
- **The PIN on the hotspot** (to settle, below).

## How the unit shows it works

- On the Pico W with its display unplugged, the owner's hand: the unit starts and its green LED flashes slowly.
- On the Pico W: a factory reset, then a computer joins the hotspot with `opentrickler` and finishes the set-up from its browser, the screen not looked at. The old per-unit password does not join.
- The screen's Wi-Fi page and code show `opentrickler`; the owner's phone joins by the code.
- `menu_tour --compare` with the set-up's code page saved into the baselines; `api_check` passing; `pin_check` as the PIN's answer below asks.
- One unit is enough (application layer): the password is handed to `chip_net_hotspot_start` as before, on both chips.

## To settle with the owner

1. **The password:** `opentrickler`, as v1.21's (proposed: it is v1.21's manual's, and a person needs nothing but the manual), or another word everyone can know.
2. **The PIN on the hotspot.** With a known password, a unit kept on its own hotspot is open to anyone in range. Proposed: when the PIN's switch is on, it guards writes on the hotspot too. The switch is off by default and turned on only at the unit, so a unit with no screen is unchanged. The exception would stay only while the unit is not yet set up, since the phone's captive-portal sheet keeps no cookie. The alternative is to leave the hotspot unguarded, as v1.21's was.

## Not in this ADR

- The web's PIN itself (ADR-016), beyond the hotspot's question above.
- A password a person chooses for the hotspot.
- The unit's name.
