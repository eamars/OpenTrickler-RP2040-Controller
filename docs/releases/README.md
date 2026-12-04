# Releases

Each release has its notes here, written before its tag:
- `<tag>.md`: the release page's text. Its first line is its title here; the page has its own, "OpenTrickler Controller `<tag>`", so it is not taken for a release of the OpenTrickler hardware (the owner, 2026-12-04);
- `<tag>_note.txt`: the short note the offer shows when it offers the update (the manifest's `note`), up to 1023 bytes.

A tag is `vX.Y.Z`. The firmware built at it reports `X.Y.Z`, and a build N commits after it `X.Y.Z-N` (`scripts/gen_version.py`). The process is the Open Weapon Mount Computer's, so both are released the same way (ADR-004, gate 3).

A **beta** is a pre-release for users: its notes give its install steps. The **formal release** that follows it is a higher version (v2.0.0 and v2.0.1 the betas, a later version the formal), so a unit on a beta is offered it over Wi-Fi: the unit offers only a version higher than its own (ADR-004). The release candidates v2.0.0 to v2.0.3 were removed and v2.0.0 given to the v2.0 beta (the owner, 2026-11-29). A unit still on one of them reports a higher version than the beta and is installed again by USB.

How a release is made:
1. Write both files, carrying into them each item of [`next.md`](next.md) (what the changes since the last release ask the notes to say), empty its list, and commit them. `build_release.py --tag` refuses a tag while `next.md` still holds an item.
2. Before tagging, try that commit on a real unit of each board: flash it, tour its menu against its baseline and run a charge (`rc_run.py flash`, `menu_tour --compare`, `charge_cycle`, as AGENTS.md says), the Pico 2 W included.
3. Tag that commit (`git tag -a v2.0.0 -m "Firmware v2.0.0"`) and push the tag.
4. The [build workflow](../../.github/workflows/cmake.yml) builds the tag with `scripts/build_release.py --tag`, which refuses a firmware that does not report exactly the tag's version and a tag without its two files. It then drafts a **pre-release** with:
   - the notes, and the files' SHA-256;
   - each file named with the version: each board's full install (`OpenTrickler-<version>-<board>_full_install.uf2` for the Pico W and the Pico 2 W, the first install by USB, also a unit brought back; `OpenTrickler-<version>-esp32s3_pico_full_install.bin` for the ESP32-S3-Pico, written by esptool), and the update images (`..._update.bin`: the Pico 2 W's, the Pico W's two, one for each slot, and the ESP32-S3-Pico's, `..._esp32s3_pico_update.bin`);
   - `manifest.json`, which gives each file's address on the release, and `SHA256SUMS`, under these names in every release.
5. Try it from the draft on each board: `gh release download <tag> --dir <folder>`, then `rc_run.py update --host <address> --manifest <folder>/manifest.json`.
6. Publish the draft, as a pre-release (a beta). GitHub's latest release skips a pre-release, so `releases/latest/download/manifest.json`, the units' default source, does not lead to it. Try it again from its address: `rc_run.py update --host <address> --manifest https://github.com/eamars/OpenTrickler-RP2040-Controller/releases/download/<tag>/manifest.json`.
7. Once a beta is published, its tag is a compatibility floor beside the latest release: `tests/release_records.py` is given it, so every later firmware reads what the beta stored. A formal release's tag is a floor too, given to it once the tag is pushed (its layouts printed by `--print-layouts` from CI's Pico W image at the tag).
8. The formal release is a tag of its own, higher than the beta's, made by steps 1 to 5. Its notes carry, beside what changed since the beta, a section "Coming from v1.21" for the users who install it from v1 (`next.md` holds it). Publish it as the latest release: on the draft's page untick "Set as a pre-release" and tick "Set as the latest release". Then:
   - read `https://github.com/eamars/OpenTrickler-RP2040-Controller/releases/latest/download/manifest.json`: it gives the release's version;
   - with no OTA server running on the PC (`tools/ota_server.py` takes over every unit's poll), a unit on the beta whose update source is GitHub's (`settings/update` `source`; the bench's units store the PC's) checks for an update, is offered the release, downloads it and confirms it: the first fetch from GitHub by a unit.
