# The agent-facing API's wording: what confuses an agent

An agent reading a unit found internal words in what the unit serves to it: `(ADR-xxx)` tags, notes of the firmware's history, and words that mean something only to the developers. This list keeps track of each, where it is, and the wording put in its place. It is no ADR (the owner, 2026-12-07): a wording change, nothing stored, no screen.

**What was read** (2026-12-07, `main` at 44c96226): every text the unit serves to a client: the guide (`agent_guide.md`, also `/llms.txt`), the index (`api_v1.c`), the schema (`api_v1_commands.c`, `settings.c` and each module's settings table), the error messages, the job steps' words, and the replies' field names (from `tests/web_test_data.json`). Source comments and console lines are not served and are not on this list.

**Closed** (2026-12-07): every item built at the owner's word, and proven on the Pico W (below). The list stays as the record; a new finding starts a list of its own.

**How a build is checked:** the index, the schema and the guide read from a unit (`GET /api/v1`, `GET /api/v1/schema`, `GET /api/v1/agent`) and searched for `ADR`, `build`, `menu` and the other words below; none left but those kept on purpose. The index and the schema read whole (each an item a chunk: 1,526 bytes at most), and the guide stays under 8 KB.

Status: **open** (proposed), **built**, **declined**. Where the built wording differs from the first proposal, the built one is given.

## 1. Notes of the development's progress, with no context

| # | Where | Served now | Proposed | Status |
|---|---|---|---|---|
| 1.1 | `api_v1.c:402`, index, `/api/v1/calibration` | "the calibration (ADR-009 step 1): its part and step, ..." | "the calibration: its part and step, ..." | built |
| 1.2 | `api_v1.c:422`, index, `/api/v1/gate/walk` | "the gate set up by watching it (ADR-020): ..." | "the gate set up by watching it: ..." | built |
| 1.3 | `api_v1.c:449`, index, `/api/v1/update` | "the firmware update (ADR-004): ..." | "the firmware update: ..." | built |
| 1.4 | `api_v1_commands.c:2827`, schema, `POST /api/v1/gate/walk/start` | "sets the gate up by watching it (ADR-020): ..." | "sets the gate up by watching it: ..." | built |
| 1.5 | `api_v1_commands.c:2862`, schema, state `activity` `view` | "never reported since ADR-010 (a job takes the screen from any page); kept as a name of v1" | "never reported by this firmware" | built |
| 1.6 | `api_v1_commands.c:2864-2866`, schema, `activity` `update`, `calibration`, `gate_walk` | "a firmware update (ADR-004)", "a part of the calibration (ADR-009)", "the servo gate set up by watching it (ADR-020)" | the same, the tags dropped | built |
| 1.7 | `api_v1_commands.c:2926`, schema, event `gate_walk` `started` | "the gate set up by watching it (ADR-020), where the build carries a gate" | "the gate set up by watching it, on a unit with a servo gate" | built |

## 2. Internal phrases

| # | Where | Served now | Why it confuses | Proposed | Status |
|---|---|---|---|---|---|
| 2.1 | `agent_guide.md:14` | "`build_type` \"Debug\" is how every release is built: the firmware is kept easy to step through." | **A wrong name:** the unit replies `firmware.build` (`GET /api/v1/system`); `build_type` is the C variable's. An agent looks for a field that is not there. "Step through" is a debugger's word | "`firmware.build` \"Debug\" (`GET /api/v1/system`) is how every release is built, so the firmware is easy to debug: it is no fault." | built |
| 2.2 | `api_v1.c:451` index, `api_v1_commands.c:2549` schema, `/api/v1/update/start` | "the menu takes it", "the menu takes it and it holds the screen" | The menu is the screen's list to a person; here it is the firmware's task that runs a job | "the unit takes it and its screen shows it" | built |
| 2.3 | `api_v1_commands.c:2875`, `2880`, `2886`, schema, states `update`, `charge`, `purge` `starting` | "asked, and the menu has not begun it yet" | as 2.2 | "asked, and not begun yet" | built |
| 2.4 | `api_v1_commands.c:2861`, schema, `activity` `none` | "no job: the menu's forms" | "Forms" is the code's word for the settings pages | "no job runs" | built |
| 2.5 | `api_v1.c:84`, `99`; `api_v1_commands.c:2012` | "this build has no screen" | "Build" is a developer's word; to an agent the unit has a screen or not | "this unit has no screen" | built |
| 2.6 | `api_v1_commands.c:173`, `2465`, `2491`; `scale.c:184` | "the stored make of scale is not in this build", "none: the stored make is not in this build" | as 2.5; the person can act on it only by choosing another make | "this firmware cannot read the stored make of scale: choose one in settings/scale" (and `scale.c:184`: "none: this firmware cannot read the stored make"); the schema's two lines on `no_scale` the same | built |
| 2.7 | `http_server.c:1019` | "no such path on this build" | as 2.5 | "no such path: GET /api/v1 lists them" | built |
| 2.8 | `api_v1_commands.c:2458`, schema, `POST /api/v1/agent/hello` | "... send it only when no person reads the screen for a test" | The bench's rule for the developers' screen tours; it reads as "don't send it while the person looks", the opposite of the guide's first step | the clause dropped | built |
| 2.9 | `update.c:169`, refusal `not_an_update` | "not an update image: it carries no try-before-you-buy mark" | The RP2350's boot ROM's term | "not an update image: send the release's update image" | built |
| 2.10 | `api_v1_commands.c:2876`, schema, `update` `checking` | "its SHA-256, its board and its seal checked" | "Seal" is not said anywhere else | "all of the image in: its slot, its board and the SHA-256 it carries checked" (the seal is picotool's SHA-256 in the image) | built |
| 2.11 | `api_v1.c:418`, index, `/api/v1/scale` | "the scale: its weight, the driver that runs, its rhythm" | "Rhythm" names no field; the reply has `usual_interval_ms` | "the scale: its weight, the driver that runs, how often it sends" | built |

## 3. Terms with no context

| # | Where | Served now | Why it confuses | Proposed | Status |
|---|---|---|---|---|---|
| 3.1 | the guide (4 places), the throw's schema (`coarse_s`, `fine_s`, `coarse_stop`, `fall`), `calibration/pour`; the charge's settings say "coarse trickler", the powder profile's "coarse motor", the purge's "both tricklers" | the **tube**, the **trickler**, the **motor**: three names for one part | An agent cannot tell whether the "fine tube" in the guide is the "fine trickler" of `fine_stop_threshold` and the "fine motor" of `fine_kp` | One word everywhere an agent reads: **trickler** (the screen's word, and the product's). "Motor" stays where the motor itself is meant (`settings/motors`) | built (the owner chose "trickler", 2026-12-07) |
| 3.2 | `api_v1_commands.c:1699`, `1732`, replies of `GET /api/v1/update`: `running.block`, `found.block` | `"version": "2.0.3-414", "block": "2.0.3-255"` | Two versions that disagree, unexplained. The block's is the one an update is compared by (`not_newer`) | the field kept (the portal reads the reply); the index's line for `/api/v1/update`: "the image running, its slot and its block (the version an update is compared by)" | built |
| 3.3 | `api_v1_commands.c:1741`, `found.bench` | `"bench": null` | A developer's local update server | the field kept; the same line: "the poll and the release found, its bench a local update server's address (null: the stored source)" | built |
| 3.4 | `api_v1.c:449`, index, `/api/v1/update`; reply's `takes` | "the image this unit takes" (`"takes": "pico_w_b"`) | Says neither that it is an image's name nor what its parts are | the same line: "takes, the update image this unit takes, by its board and slot" | built |
| 3.5 | `api_v1.c:422`, index, `/api/v1/gate/walk` | "... the try's round" | "Try" is a step's answer; "round" is said nowhere else | "and while its speeds are tried, which try of how many" (the reply's `trying`: `{round, of}`) | built |
| 3.6 | `api_v1.c:402`, index; `calibration/save` and its events | "the records it found" | "Records" is the code's word for what is stored | the reply's field is `records`, so the word stays, glossed: "its records (what it measured)", "keeps and stores the calibration's records, what it measured" | built |
| 3.7 | `api_v1_commands.c:1817`, `2562`, `2945`, `update.c:432` | "confirmed once on its network" | Whose network, and what "on" asks | "confirmed once it rejoins its Wi-Fi network" | built |

3.1 left two places as they are: the calibration's screen words ("Fine tube 0.12 rev/s", "Fine tube: no powder"), which the API serves as the screen shows them: changing them is a change to the screen, with its mock and its menu baseline, not to this list; and the motors' own settings (`settings/motors`, "Coarse motor"), which are the motor.

## Kept as they are, on purpose

- **Claude-chan and "<name> is watching ya!"** in the hello: the owner's mode for agents, and its text says what the screen shows.
- **The job steps' words** (`calibration_steps.c`, `gate_walk_steps.c`): the screen's words for a person, served as they are so the agent says what the person sees. `tests/web_test_steps.json` holds a copy.
- **The field names of the replies** (`block`, `bench`, `takes`, `build`): the portal and other clients read them; a name is described where it confuses (3.2 to 3.4), never renamed.
- **`GET /api/v1/debug`** (the guide's last section): its reply is the developers' (lwIP's pools, the heap), but the guide sends an agent there only to pass it on when a person debugs.
- **Console lines** with ADR tags (`http_server.c:1840` and others): the development agent's console, not served.

## Proof (2026-12-07)

- Built at `2.1.2-1` (commit 8327a0c4, branch `api_wording`) for every target by `scripts/build_release.py`; `tests/host_test.py` `VERDICT PASS`.
- The bench's Pico W (opentrickler-4A82, no probe on it that day) updated over Wi-Fi through the API, from the release's `pico_w_a_update.bin`: received in 15 s, confirmed on slot A, no setting reset; its settings read the same before and after.
- What it serves, read before and after (`logs/api_wording/`): before, the index held 7 of the words above, the guide 6, the schema 26; after, none. The index and the schema parse whole, the guide is 7,065 bytes, `/llms.txt` is the guide, and an unknown path answers "no such path: GET /api/v1 lists them".
- `tests/web_test_data.json`, the stand-in's recording, still holds the old words until it is recorded again (`--record`); only the page's tests read it.
