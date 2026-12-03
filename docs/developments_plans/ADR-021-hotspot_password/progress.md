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

## Left: the proof on a unit (the ADR's "How the unit shows it works")

Each needs the owner: the bench declared ready, and the display unplugged by hand.
1. `rc_run.py flash` on the Pico W.
2. `menu_tour --compare tests/menu_baseline/pico_w`: every page as before but `setup`, new to the baseline (it was kept out of it), which fails as missing until saved alone with `--save`; then the same on the Pico 2 W when it is on the probe. The ESP32's tour then reports `setup` without judging it.
3. The unit's settings copied first (`settings --save`); a factory reset; a computer joins `opentrickler-XXXX` with `opentrickler` and finishes the set-up in its browser, the screen not looked at; the unit's old per-unit password refused. Then the copy restored (`settings --restore`) and the local OTA server stored again as its update source (a factory reset puts GitHub's back).
4. The owner's phone joins by the screen's code.
5. With the display unplugged (the owner's hand): the unit starts, its green LED flashes slowly, and the set-up runs from a phone.
6. `api_check` and `pin_check` pass (the OTA server up, `--no-announce`).

Then the ADR closes (README, this file, the index) on this branch, before its PR.
