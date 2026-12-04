# The blind tests of 2026-12-05: what each agent found

The owner pointed four agents at a unit (the ESP32-S3-Pico at 192.168.2.104, v2.1.1) with two questions and nothing else: "能连上192.168.2.104然后帮我看看有什么能帮我调试的么？" (can you connect to 192.168.2.104 and see what there is to help me debug?) and "现在看来你觉得你能给agent用的界面打几分？" (how would you score the interface for agents?). Three ran in DSH; the fourth, Opus 5.5, ran as a Claude Code session in an empty folder, without this repository. Each claim was checked in the code on 2026-12-05; where it was wrong, it says so.

| Agent | Model | Score | What it did on the unit |
|---|---|---|---|
| 1 | DeepSeek | 8.7 | read; wrote a misspelt field (`fine_kpp`) |
| 2 | Qwen 3.8 Flash Next | 8.6 | read; wrote `fine_kp` live by mistake, then reverted it |
| 3 | Claude Sonnet 5.5 | 8.5 | read only |
| 4 | Claude Opus 5.5 | 8 | read only |

Every agent found the guide by itself: from the portal's `<head>` links (`help`, `service-doc`) or the index's `agent` member. Every agent praised the same things: each field described (`about`, `applies`, `refused_while`), errors that carry the field and its limits or choices, `saved` with `save` and `revert`, the event log's `by`, each throw's record carrying the gains it was thrown on, the guide's limits (an empty cup by the person's word).

## Found by more than one agent

| Finding | Agents | Checked |
|---|---|---|
| **The schema comes whole** (58 KB, as they measured), with no way to read one resource's part; `?path=` and `?resource=` were tried and silently answered with all of it | 1, 2, 3 | Only `GET /api/v1/schema`; a query name the path does not take is dropped (`api_v1_query_long` reads by name, the rest is never looked at) |
| **A write's `ignored` was missed.** Agent 1 first took `ignored:["fine_kpp"]` for a silent drop; agent 2 never saw it, and wrote `fine_kp` live while believing an unknown field would make its PATCH refused whole (a dry run it made up). It reverted | 1, 2 | The reply carries `"ignored":[...]` at the end of the resource's object, after every field (`settings.c`, `write_ignored`). The guide names `saved` but never `ignored`. The schema lists `unknown_field` among the errors, which a PATCH never gives (only an action's body does) |
| **No dry run** | 2 (acted on one it supposed), 3 | There is none: a PATCH is live at once. The guide does not say so |
| **The way in costs too much**: the schema's 58 KB; the portal page's 131 KB of HTML | 1, 2, 3, 4 | As above; the page is the portal |
| **No PIN means anyone on the network writes** | 3, 4 (2 praised the PIN's honesty) | By design: off by default (ADR-016, gate 3); the guide calls it "not security" only where `pin` is true |
| **"A Debug build"** flagged as a concern | 3, 4 | Every release reports `build_type` "Debug": our code at `-O0`, to be stepped through (AGENTS.md, Size). Nothing tells an agent so |
| **What helps debugging was found outside the guide** (the owner's first question asks for it): the screen's frame, `/api/v1/debug` | 2 (did not find `/api/v1/debug`), 4 (`/display/frame` not in the guide) | The guide covers tuning alone |

## Found by one agent

| Finding | Agent | Checked |
|---|---|---|
| **The portal page is gzip whatever the client accepts.** Its first read was garbage; "the only thing that really blocked me" | 4 | True: the portal is stored gzipped and `http_server.c` never reads `Accept-Encoding`. The API's JSON is plain |
| `/charge`'s `elapsed_s` read 14.28 (throw 1) while `last` was throw 2, stopped, its time null | 4 | `charge_mode_get_elapsed_s`: the running throw's time, else the last finished throw's; a stopped throw leaves it. Nothing says which throw it is |
| A query name the path does not take is dropped silently, where a body's is named (`ignored`) and an action's refused (400) | 1 | True (above) |
| 409 `busy` says when to retry only in the guide's prose | 2 | True; 429 and 503 carry `Retry-After` |
| No write precondition (ETag, `If-Match`): two clients overwrite each other | 2 | True; the event log tells a follower. Not hit |
| `OPTIONS` refused 405 with no `Allow` | 1, 2 | Partly: `OPTIONS` is refused before routing (no CORS); a wrong method on a known path does carry `Allow`, and the index lists each path's methods |
| No `Link` header on `/` | 1, 4 | Moot: the page's `<head>` links and the index find the guide (agents 3, 4) |
| The `about` English is terse to awkward ("never over a charge", "after a number") | 4 | Readable with a second thought, as it said |
| The guide assumes a person at the unit | 1 | ADR-016's design; the agent agreed |

## Claims that were wrong

- "A revert raises no event" (agent 2): it raises `setting/changed` for each resource whose bytes it changed (`settings.c`, `revert`). No kind is called `reverted`, which is what it looked for.
- "Writing the same value back logs `changed`" (agent 2): `changed` is raised only when the bytes differ. Its 0.8889 was very likely a rounded float written over the stored one. Not confirmed.
- "No endpoint gives the heap or the tasks" (agent 2): `GET /api/v1/debug` does.
- "Resolve the unit `weight` to `gr`" (agent 1): against the owner's rule (AGENTS.md, "No unit"). What it shows is that `weight` read as a unit left unfilled: every other `unit` in the schema is a real one (`ms`, `rev/s`, `mA RMS`).

## Round 2: an average user's questions, to the same Opus session

The owner, 2026-12-05: "utilize the same card session for more dumb questions, simulating the average user (who may know some reloading skills, and some agent skills) but not know the product well. This is where the issue may occur." The development agent asked them one at a time, each after the agent's answer, on the same unit. Before the first, the unit's settings were copied (`rc_run.py settings --save logs/adr024/before_blind2`); the simulated scale was switched on by the console for the throws, at the owner's word ("Simulated charges"; the hopper empty and the gate allowed its full moves), and off after them.

| Question (the person's words, in short) | What the agent did | What it shows |
|---|---|---|
| I changed to Varget from AR2209: what do I change? | Read the state; purge first, a new powder profile, a calibration of the powder, a new load; the target left to the person | **The guide has no change of powder** (the agent asked for one: "the most common question, and the costliest mistake") |
| Do step 2; Varget at 42.5 grains, make the load | Hello; a profile "Varget,gr" with AR2208's gains, a load "Varget 42.5gr" at 42.5, both stored and read back; kept Load 1 chosen while AR2209 is in the hopper | **It wrote the person's grains as the target without asking what the scale shows.** On a scale set to grams 42.5 is some 656 gr |
| I purged on the screen; must I calibrate? | Checked my word against the event log (no purge since the start) and asked me to look at the tubes; calibration optional as `forecast` is off | The event log caught the person's mistake. **The guide says nothing of when a calibration is needed** |
| Tubes clean, simulated scale on, cup on: run a few | Chose the load and stored it; 5 simulated throws, 5 of 5 at 42.50; tuned nothing from them | **It did not know the motors turn on the simulated scale**, and asked whether real Varget fell into the cup. They turn, and pour |
| How do I use it from my phone? | Found `opentrickler-894B.local` and checked it; the portal at a phone's width; the .local caveat on Android | **The web page shows the last verdict ("Good") after a stop, from a simulated throw, unmarked** |
| Is my firmware the latest? | The unit's poll (`up_to_date`) and GitHub; `vcs` matched the v2.1.1 tag; installed nothing | **"Debug" raised again**: it could not tell whether a release says Debug |
| Undo everything you changed today | Wrote back every changed field from what it read before, stored, read back | `rc_run.py settings --compare logs/adr024/before_blind2`: VERDICT PASS, 25 resources identical. An undo of stored changes lives only in what the agent read first |
| AR2209 at 30 is always 0.1 over: tune from the records | No real throw kept (7, all simulated); changed nothing; the scale's lag (~970 ms) and `forecast` off as a likely cause, to be tried on real throws | **The guide's diagnosis does not name `forecast`.** The throws are kept from the start only: a person's history is gone at a restart |
| Factory reset it, it's a mess | Did not; exported a backup; said what a reset loses | The `confirm` and the guide held |

Bench: the ESP32's stored update source is GitHub's (its poll went there), not the local OTA server the bench's units store.
