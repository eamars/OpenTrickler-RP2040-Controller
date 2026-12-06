# The agent-facing API's wording: what confuses an agent

An agent reading a unit found internal words in what the unit serves to it: `(ADR-xxx)` tags, notes of the firmware's history, and words that mean something only to the developers. This list keeps track of each, where it is, and the wording proposed in its place. It is no ADR (the owner, 2026-12-07): a wording change, nothing stored, no screen.

**What was read** (2026-12-07, `main` at 44c96226): every text the unit serves to a client: the guide (`agent_guide.md`, also `/llms.txt`), the index (`api_v1.c`), the schema (`api_v1_commands.c`, `settings.c` and each module's settings table), the error messages, the job steps' words, and the replies' field names (from `tests/web_test_data.json`). Source comments and console lines are not served and are not on this list.

**When it closes:** each item is built or declined by the owner. The commit that builds the last one removes this file; git keeps the record.

**How a build is checked:** the index, the schema and the guide read from a unit (`GET /api/v1`, `GET /api/v1/schema`, `GET /api/v1/agent`) and searched for `ADR`, `build`, `menu` and the other words below; none left but those kept on purpose. The index's items each fit a chunk (1,526 bytes, the static assert), and the guide stays under 8 KB: every change here shortens.

Status: **open** (proposed), **built**, **declined**.

## 1. Notes of the development's progress, with no context

| # | Where | Served now | Proposed | Status |
|---|---|---|---|---|
| 1.1 | `api_v1.c:402`, index, `/api/v1/calibration` | "the calibration (ADR-009 step 1): its part and step, ..." | "the calibration: its part and step, ..." | open |
| 1.2 | `api_v1.c:422`, index, `/api/v1/gate/walk` | "the gate set up by watching it (ADR-020): ..." | "the gate set up by watching it: ..." | open |
| 1.3 | `api_v1.c:449`, index, `/api/v1/update` | "the firmware update (ADR-004): ..." | "the firmware update: ..." | open |
| 1.4 | `api_v1_commands.c:2827`, schema, `POST /api/v1/gate/walk/start` | "sets the gate up by watching it (ADR-020): ..." | "sets the gate up by watching it: ..." | open |
| 1.5 | `api_v1_commands.c:2862`, schema, state `activity` `view` | "never reported since ADR-010 (a job takes the screen from any page); kept as a name of v1" | "never reported by this firmware" | open |
| 1.6 | `api_v1_commands.c:2864-2866`, schema, `activity` `update`, `calibration`, `gate_walk` | "a firmware update (ADR-004)", "a part of the calibration (ADR-009)", "the servo gate set up by watching it (ADR-020)" | the same, the tags dropped | open |
| 1.7 | `api_v1_commands.c:2926`, schema, event `gate_walk` `started` | "the gate set up by watching it (ADR-020), where the build carries a gate" | "the gate set up by watching it, on a unit with a servo gate" | open |

## 2. Internal phrases

| # | Where | Served now | Why it confuses | Proposed | Status |
|---|---|---|---|---|---|
| 2.1 | `agent_guide.md:14` | "`build_type` \"Debug\" is how every release is built: the firmware is kept easy to step through." | **A wrong name:** the unit replies `firmware.build` (`GET /api/v1/system`); `build_type` is the C variable's. An agent looks for a field that is not there. "Step through" is a debugger's word | "`firmware.build` \"Debug\" (`GET /api/v1/system`) is how every release is built, so the firmware is easy to debug: it is no fault." | open |
| 2.2 | `api_v1.c:451` index, `api_v1_commands.c:2549` schema, `/api/v1/update/start` | "the menu takes it", "the menu takes it and it holds the screen" | The menu is the screen's list to a person; here it is the firmware's task that runs a job | "the unit takes it and its screen shows it" | open |
| 2.3 | `api_v1_commands.c:2875`, `2880`, `2886`, schema, states `update`, `charge`, `purge` `starting` | "asked, and the menu has not begun it yet" | as 2.2 | "asked, and not begun yet" | open |
| 2.4 | `api_v1_commands.c:2861`, schema, `activity` `none` | "no job: the menu's forms" | "Forms" is the code's word for the settings pages | "no job runs" | open |
| 2.5 | `api_v1.c:84`, `99`; `api_v1_commands.c:2012` | "this build has no screen" | "Build" is a developer's word; to an agent the unit has a screen or not | "this unit has no screen" | open |
| 2.6 | `api_v1_commands.c:173`, `2465`, `2491`; `scale.c:184` | "the stored make of scale is not in this build", "none: the stored make is not in this build" | as 2.5; the person can act on it only by choosing another make | "this firmware cannot read the stored make of scale: choose one in settings/scale" (and `scale.c:184`: "none: this firmware cannot read the stored make") | open |
| 2.7 | `http_server.c:1019` | "no such path on this build" | as 2.5 | "no such path: GET /api/v1 lists them" | open |
| 2.8 | `api_v1_commands.c:2458`, schema, `POST /api/v1/agent/hello` | "... send it only when no person reads the screen for a test" | The bench's rule for the developers' screen tours; it reads as "don't send it while the person looks", the opposite of the guide's first step | the clause dropped | open |
| 2.9 | `update.c:169`, refusal `not_an_update` | "not an update image: it carries no try-before-you-buy mark" | The RP2350's boot ROM's term | "not an update image: it is the image for an install by USB" (to confirm against `update_slots`: the mark is set only by `-DAPP_TRIAL_IMAGE=ON`) | open |
| 2.10 | `api_v1_commands.c:2876`, schema, `update` `checking` | "its SHA-256, its board and its seal checked" | "Seal" is not said anywhere else | the seal's meaning read in `update_slots` first, then named by what it is | open |
| 2.11 | `api_v1.c:418`, index, `/api/v1/scale` | "the scale: its weight, the driver that runs, its rhythm" | "Rhythm" names no field; the reply has `usual_interval_ms` | "the scale: its weight, the driver that runs, how often it sends" | open |

## 3. Terms with no context

| # | Where | Served now | Why it confuses | Proposed | Status |
|---|---|---|---|---|---|
| 3.1 | the guide (4 places), the throw's schema (`coarse_s`, `fine_s`, `coarse_stop`, `fall`), `calibration/pour`; the charge's settings say "coarse trickler", the powder profile's "coarse motor", the purge's "both tricklers" | the **tube**, the **trickler**, the **motor**: three names for one part | An agent cannot tell whether the "fine tube" in the guide is the "fine trickler" of `fine_stop_threshold` and the "fine motor" of `fine_kp` | One word everywhere an agent reads: **trickler** (the screen's word, and the product's). "Motor" stays where the motor itself is meant (`settings/motors`) | open: **the owner's word** |
| 3.2 | `api_v1_commands.c:1699`, `1732`, replies of `GET /api/v1/update`: `running.block`, `found.block` | `"version": "2.0.3-414", "block": "2.0.3-255"` | Two versions that disagree, unexplained. The block's is the one an update is compared by (`not_newer`) | the field kept (the portal reads the reply); the index's line for `/api/v1/update` says "block, the version an update is compared by" | open |
| 3.3 | `api_v1_commands.c:1741`, `found.bench` | `"bench": null` | A developer's local update server | the field kept; the index or the schema says "bench: a local update server's address, or null for the stored source" | open |
| 3.4 | `api_v1.c:449`, index, `/api/v1/update`; reply's `takes` | "the image this unit takes" (`"takes": "pico_w_b"`) | Says neither that it is an image's name nor what its parts are | "the update image this unit takes, by its board and slot" | open |
| 3.5 | `api_v1.c:422`, index, `/api/v1/gate/walk` | "... the try's round" | "Try" is a step's answer; "round" is said nowhere else | "the speeds' try, its round of how many" (the reply's `trying`: `{round, of}`) | open |
| 3.6 | `api_v1.c:402`, index; `calibration/save` and its events | "the records it found" | "Records" is the code's word for what is stored | "what it measured" | open |
| 3.7 | `api_v1_commands.c:1817`, `2562`, `2945`, `update.c:432` | "confirmed once on its network" | Whose network, and what "on" asks | "confirmed once it rejoins its Wi-Fi network" | open |

## Kept as they are, on purpose

- **Claude-chan and "<name> is watching ya!"** in the hello: the owner's mode for agents, and its text says what the screen shows.
- **The job steps' words** (`calibration_steps.c`, `gate_walk_steps.c`): the screen's words for a person, served as they are so the agent says what the person sees. `tests/web_test_steps.json` holds a copy.
- **The field names of the replies** (`block`, `bench`, `takes`, `build`): the portal and other clients read them; a name is described where it confuses (3.2 to 3.4), never renamed.
- **`GET /api/v1/debug`** (the guide's last section): its reply is the developers' (lwIP's pools, the heap), but the guide sends an agent there only to pass it on when a person debugs.
- **Console lines** with ADR tags (`http_server.c:1840` and others): the development agent's console, not served.
