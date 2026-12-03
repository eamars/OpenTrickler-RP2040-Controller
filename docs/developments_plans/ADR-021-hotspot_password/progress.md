# ADR-021: progress

## 2026-12-04: built, not yet proven on a unit

Started at the owner's word: "I'm not around, so I cannot verify ADR-022 or ADR-020 yet. So I want you to work on ADR-021 first." The bench was not declared ready in this session, so nothing touched a unit. Branch `adr021_gate1`, from `10f283ba`.

**Built:**
- **The password:** `access_point_mode_key()` gives `opentrickler` (`access_point_mode.c`). `unit_id_hotspot_key`, its alphabet and `access_point_mode_init` are gone; the unit's id and host name are made as before (`unit_id_get`). The screen's Wi-Fi page and the set-up's code read the same call, unchanged.
- **The code still fits:** `WIFI:T:WPA;S:opentrickler-XXXX;P:opentrickler;;` is 47 bytes, QR version 3 at level L (segno), the most the view draws (`VIEW_CODE_VERSION_MAX`); it was 43 with the old key.
- **The Wi-Fi page's row:** "Password opentrickler" fits the 12864's row (`tools/ui_mock/setup_12864.py`, its key now `opentrickler`).
- **The manual** (`connect_to_wireless.md`): the password, a section for a unit without a screen (the green LED, the hotspot in the list, the password, the page; the address noted at step 5, as nothing else shows it), and one line that anyone near a unit on its hotspot who knows the password can use it. Its two pictures with the key (the Wi-Fi page, the code) drawn again from the mock: each differs from the old only where the key is (the password's value; the code's square).
- **README:** the set-up line names the password. **Release notes** (`docs/releases/next.md`): the password back, and why.
- **The tools:** `rc_run.py`'s secret pages are gone; the set-up's code (`setup`) is now a page of the tour, reported and not judged (`MENU_TOUR_LIVE_PAGES`), as the Wi-Fi page is: it holds the unit's hotspot name, and the ESP32 compares against the Pico 2 W's pictures. The ESP32's `chip_id` comment no longer speaks of a key. AGENTS.md follows.

**Checked off the unit:**
- Both Pico images built (`build_pico_2w.ps1`, `build_pico_w.ps1`), and the ESP32-S3-Pico's (`build_esp32s3_pico.ps1`); no warning from a changed line. Neither Pico image has `unit_id_hotspot_key` or `access_point_mode_init`; both carry the string `opentrickler`. The Pico W's flash: 952.5 KB of 1,016 KB.
- `tools/module_graph.py`: `VERDICT PASS`. `tests/host_test.py`: `VERDICT PASS`.

## 2026-12-04: proven on the Pico W

At the owner's word: "You have the access to this computers wifi, so I like you to try and verify on the device." The bench's Pico W (G&G JJB on it), reached by the probe, its web over the network, and the PC's own Wi-Fi adapter for the hotspot (the PC is on its wired network, so the session kept its own link throughout). Logs in `logs/rc/` from 09:59 to 10:07.

- **Before:** the unit ran 2.0.1-21-dirty; its settings copied (`settings --save logs/adr021/before`).
- **Flash:** `rc_run.py flash` of `0043c8bb`, built clean: the console reports 2.0.1-37. `VERDICT PASS`.
- **Menu tour** (`--compare tests/menu_baseline/pico_w`, the inversion off and reverted after): `setup` new, as expected; the Charge page and the powders' list differ by the load the unit chose since its baseline was saved (308 for 6.5CM, as AGENTS.md already records), nothing else. `setup`'s picture saved into the baseline alone. **Its code read off the snap** (the 29 modules, the format bits L and mask 2, the data unmasked and read): `WIFI:T:WPA;S:opentrickler-4A82;P:opentrickler;;`, what a phone's camera joins with.
- **The hotspot, without a factory reset:** a reset wipes the unit's stored Wi-Fi key, and an agent does not type the owner's Wi-Fi password. So the unit's `enable` (Join a network) was stored off and the unit restarted: it started as its own hotspot, `opentrickler-4A82`, WPA2-Personal, its network and key kept. From the PC's Wi-Fi:
  - the old key's form (`k7m2x9pq`) **refused** (not joined in 20 s);
  - `opentrickler` **joined in 2 s**, the PC given 192.168.4.16 by the unit; `GET /api/v1/network` there answered `access_point`;
  - **the set-up in the browser** at `http://192.168.4.1/#setup`, the screen not looked at: the networks heard listed, "Skip: keep the unit's own hotspot", the scale (the G&G's weight live), the motors (both drivers found), Ready, "Start using it", then the Charge page. The Wi-Fi step was skipped, not joined: its join is the same code as before, and joining needs the owner's Wi-Fi password;
  - the unit's Wi-Fi page meanwhile: "Its own access point", `opentrickler-4A82`, Password `opentrickler`, 192.168.4.1.
  Then the PC's hotspot profile deleted and its Wi-Fi left disconnected, `enable` stored on again, the unit restarted: back on its network at its address.
- **Settings:** `settings --compare logs/adr021/before`: `VERDICT PASS`, every field as before.
- **`api_check` and `pin_check`:** `VERDICT PASS` each, the local OTA server up with `--no-announce` and stopped after; the unit restarted once more, so the offer it had seen of the served v2.0.2-64 went (its poll then failed, as with the server stopped).

## Left

- **The owner's two checks by hand**, or their waiver: the display unplugged, the unit started and set up from a phone; the owner's phone joining by the screen's code (its content read above).
- **The Pico 2 W's baseline** has no `setup` picture: its next tour fails on it as a new page until it is saved there, that picture alone (AGENTS.md says so).

Then the ADR closes (README, this file, the index) on this branch, before its PR.
