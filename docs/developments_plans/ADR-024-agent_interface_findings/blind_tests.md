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
