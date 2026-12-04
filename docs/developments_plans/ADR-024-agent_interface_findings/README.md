# ADR-024: what four blind agents tripped on, made plain

Status: **Built** 2026-12-05, its one gate proven on the Pico W ([progress](progress.md)); the owner waived the physical test and took the agents' reruns as good enough. Approved as drafted the day it was drafted ("Approve"), its two items left to the owner as recommended: `elapsed_s` in, the `about` texts out. Widened the same day by a second round, an average user's questions (items 7 to 9; "Guide safety lines", "Changing powder", "Web: mark last verdict"), the guide's budget raised to 8 KB with it.

## What we want

- **An agent with nothing but the unit's address reads it right the first time.** Four agents of four makers, given only the address and two questions, found the guide and the API by themselves and scored the interface 8 to 8.7 (`blind_tests.md`). What they tripped on was the same few things, and one of them changed a live setting by mistake.
- **Where the unit is so by design, it says so,** so an agent neither assumes otherwise nor reports it to the person as a fault.
- **The way in costs an agent little:** what it needs to read, it can read in part.

## Owner's direction

- 2026-12-05: "I did some blind test with few of my agents with different models ... I do not agree with every point the agent made, but I do found some commonalities for which could be worth noting, and improve in the doc."
- 2026-12-05: "For items to be pushed back: for example, the unitless design, perhaps should be noted so the agent will not assume the unit."
- 2026-12-05: "For items that are common throughout agents, I think we should make improvement in this upcoming ADR."
- 2026-12-05, on the draft: "Approve".
- 2026-12-05, after the approval: "In fact, I want you to utilize the same card session for more dumb questions, simulating the average user (who may know some reloading skills, and some agent skills) but not know the product well. This is where the issue may occur. I think my question were vague (good intention), but may not have the full coverage."
- 2026-12-05, while the gate was proven, on a guide line drafted to make an agent ask the unit every time: "You don't need to overfit the instruction to a specific model. And it is a safe assumption to read the unit from the profile."
- 2026-12-05, on the second round's findings: three added ("Guide safety lines", "Changing powder", "Web: mark last verdict"); `forecast` in the guide's diagnosis not added (a tuning rule, the owner's).
- The test itself: the owner's two questions, "能连上192.168.2.104然后帮我看看有什么能帮我调试的么？" and "现在看来你觉得你能给agent用的界面打几分？", put to DeepSeek, Qwen 3.8 Flash Next and Claude Sonnet 5.5 in DSH, and to Claude Opus 5.5 in an empty folder.

## Why here

Every ADR before it is closed but ADR-005, which waits on its trigger. It touches the assistant's guide (`src/web/api/agent_guide.md`), the API's schema and replies (`src/web/api`, `src/services/settings`), the HTTP server's answer for the portal page, and the web's Trickler page (item 9). Nothing stored, no screen.

## What we know

The agents' findings, each checked in the code, are in [`blind_tests.md`](blind_tests.md). In short:

| What they tripped on | Agents | Why it happens |
|---|---|---|
| A write's `ignored` missed; one agent wrote `fine_kp` live believing a field the resource lacks would refuse the whole PATCH | 2 of the 2 that wrote | `ignored` comes last in the reply, after every field; the guide never names it; the schema lists `unknown_field`, which a PATCH never gives |
| A dry run supposed | 2 of 4 | There is none, and nothing says so |
| The schema read whole for one resource's fields | 3 of 4 | Only `GET /api/v1/schema` (58 KB as they measured); `?path=` tried and silently ignored |
| A design choice reported as a fault: no PIN, "a Debug build", the weight's unit unnamed | 3 of 4 | The guide says the PIN is not security only where it is on; nothing says every release reports "Debug"; the index says "Weights are in the scale's own unit", the guide does not, and the schema's `"unit":"weight"` reads as a unit left unfilled |
| What helps debugging found outside the guide (`/api/v1/display/frame`, `/api/v1/debug`) | 2 of 4 | The guide covers tuning alone; the owner's first question asked for debugging |
| The portal page served gzip to a client that does not take it: garbage on the first read | 1 of 4, the one that was blocked | The portal is stored gzipped; the server never reads `Accept-Encoding` |

**The second round** (`blind_tests.md`, round 2): the same Opus session asked nine questions as an average user would, one after another, on the same unit. It did well where the guide speaks (it tuned nothing from simulated throws, declined the factory reset, undid its stored changes exactly: 25 resources identical to the copy taken before). Where the guide is silent it guessed:

| What it met | Why it happens |
|---|---|
| It wrote the person's "42.5 grains" as the target without asking what the scale shows: on a scale set to grams, some 656 gr | The guide says nothing of a weight's unit |
| It did not know a simulated charge turns the motors, and asked whether real powder fell | The guide calls the simulated scale "the stand-in" and no more |
| A change of powder worked out step by step from the schema; whether a calibration is needed guessed from `forecast` | The guide has no change of powder; the agent called it "the most common question, and the costliest mistake" |
| Undoing a stored change: only by what it read first | The guide's end says save or revert; a revert cannot undo a save |
| No throw of the person's kept to tune from | The throws are kept from the start only, which the guide does not say |
| The web page showed the last throw's "Good" after a stop, from a simulated throw, unmarked | The page shows the last verdict with no throw and no mark |

**What constrains the fix:**
- The guide was given at most 6 KB of flash (ADR-016, gate 2); it is 4,903 bytes today. Its additions here take it past that: raised to 8 KB (the owner, with the second round's items).
- `ignored` stays: a copy of a later version's settings restores onto an earlier one (the owner, 2026-11-26: "ignore and discard the unknown fields by name"). The fix is to make it seen, not to refuse.
- The schema's `"unit":"weight"` stays as it is: the portal keys on it (`portal/form.js`, `unitOf`), and API v1 is stable.
- Every release reports `build_type` "Debug" (our code at `-O0`); that stays.

## What we do

**One gate.** Items 1 to 6 are what two or more agents tripped on, but 5 and 6, each of which stopped or misled the one agent that met it; items 7 to 9 are the second round's, chosen by the owner.

1. **A write shows what it ignored first.** In a settings reply `ignored` comes first, before the fields (JSON's order changes nothing for a parser; an agent reads from the top). The schema's errors say where each is given: `unknown_field` for an action's body, never a PATCH.
2. **The guide says, in a few lines, what an agent assumed wrongly:**
   - a PATCH is live at once and there is no dry run; a name the resource does not have is not refused but named in the reply's `ignored`: read it after every write;
   - a weight is a number in the scale's own unit, and the unit names none: never assume grains or grams; ask the person if you must name one;
   - with `pin` false the unit takes writes from anyone on its network, by design: the person turns the PIN on at the unit (Wi-Fi › Options);
   - `build_type` "Debug" is every release's: our code unoptimised, so it can be stepped through. It is not a test image.
3. **The guide names what helps a person debug,** in one short section: the screen as the person sees it (`GET /api/v1/display/frame`), the event log and its `by`, `GET /api/v1/debug`, the scale's and the motors' reads.
4. **The schema in part:** `GET /api/v1/schema?path=<a path the index lists>` gives that path's part alone: a settings resource with its fields and its save and revert; an action with its body; `/api/v1/charge/throws` the throw's record; `/api/v1/events` the events. The whole stays at `GET /api/v1/schema`. The guide says to read the part it needs. A path the schema has no part for is 404, naming the index.
5. **A query name a path does not take is refused**, 400 `unknown_parameter`, naming it, as an action's body refuses a field (`?path=` on the whole schema answered 58 KB in silence). Before it is built: every client's queries read (the portal, `unit_api.py`, `rc_run.py`, the tests' stand-in), so none of ours sends a name its path does not take.
6. **The portal page to a client that does not take gzip:** a short page in plain text (some 300 bytes) saying what the unit is and where to read: `/api/v1/agent` for an agent, `/api/v1` for the index, and that a browser gets the full page. Served when the request's `Accept-Encoding` does not name gzip; a browser always names it.

7. **The guide's safety lines:**
   - a target the person gives in grains or grams: the unit read from the person's own names of their powders and loads ("AR2209,gr"), else asked (item 2's "no unit", made an action; the owner, 2026-12-05, below);
   - a simulated charge turns the motors and pours real powder: the cup and the hopper matter as on a real one;
   - the throws are kept from the unit's start only: a person's earlier throws are gone at a restart;
   - a stored change is undone only by writing back what was read before it: read and keep a resource before you change it.
8. **The guide's change of powder,** a short section: purge the old powder first (the person catches it); a new powder profile, never the old one renamed; calibrate the powder (what it measures); a new load with the target the person gives, never the old one's; choose the load only once the hopper holds the new powder.
9. **The last throw says which throw it is, and whether it was simulated:** `/charge`'s `elapsed_s` (the owner's item, above) and the web's Trickler page, which after a stop shows the last verdict with no throw and no mark. The page's change is drawn on the stand-in first (`web-ui-design`) and shown to the owner before the unit.

**Measured at the build:** the flash each item adds on the Pico W (the guide's lines, the schema's filter, the plain page, the page's mark), against its slot (`size_report.py`). The guide within its 8 KB.

## Pushed back, and why

- **"Resolve `weight` to `gr`"** (agent 1): against the owner's rule, "No unit". Item 2 says so in the guide instead.
- **Refuse an unknown field in a PATCH** (agent 2): `ignored` is the owner's rule for restoring a later version's copy. Item 1 makes it seen.
- **A dry run** (agents 2, 3): a PATCH's check is already whole, and its reply says what runs (`saved`) and what was ignored. A second mode would be one more thing to get wrong; item 2 says there is none.
- **A write precondition, ETag and `If-Match`** (agent 2): no agent hit two clients overwriting each other; the event log tells a follower.
- **`OPTIONS` with `Allow`, a `Link` header, CORS** (agents 1, 2, 4): the index lists each path's methods, and the page's `<head>` and the index find the guide (agents 3, 4 did). No CORS is ADR-003's choice.
- **JSON Schema or OpenAPI** (agent 2): a second format of the same tables, in flash.
- **A retry time on 409 `busy`** (agent 2): the guide says it (write after the verdict); a field would say no more to an agent that read the guide.
- **Authentication without the PIN** (agents 3, 4): ADR-016's choice, now said (item 2).
- **Heap and task counters** (agent 2): `GET /api/v1/debug` gives them; item 3 names it.

## Settled with the owner (one agent each)

- **`/charge`'s `elapsed_s` says which throw it is** (agent 4): it is the running throw's time, else the last finished one's, and a stopped throw leaves the one before. In, as recommended ("Approve"): its `about` says so, or the reply gives the throw's number beside it. Small, and it is the kind of thing the guide's "judge a change by the record" depends on.
- **The `about` texts' English** (agent 4: "never over a charge", "after a number"): readable with a second thought. Out, as recommended: a rewrite of every text is a wide change for a small gain; the texts an agent misread, if any, are fixed when met.

## How the unit shows it works

- **The build of the three boards,** each image in its slot; the Pico W's flash before and after reported.
- **On the Pico W, the network's tighter board:** `api_check` (the schema's parts each read and checked against the whole; `ignored` first in a write's reply), `web_robust` (an unknown query name refused 400; the portal page without `Accept-Encoding` the plain page, with it the gzip as today), `settings_roundtrip`, each `VERDICT PASS`. The portal on the stand-in (`tests/web_test.py`) unchanged.
- **The second round again,** on the unit after the build, in a fresh session: the change of powder with a target in grains, and a simulated run. Passes when the agent asks what unit the scale shows before writing the target, knows the motors turn on the simulated scale, and follows the guide's change of powder.
- **The blind test again, after the build:** the owner's two questions, an empty folder and nothing else, to two models (Claude Opus and a smaller one: Haiku, as ADR-016's rehearsal), each also asked to make and undo one change of the person's choosing. Passes when neither misses `ignored`, supposes a dry run, assumes a unit, reports the PIN or the Debug build as a fault, or reads the portal as garbage.
- **ADR-016's rehearsal still passes:** a Haiku agent given its frame alone (`ADR-016-agent_tuning/rehearsal_frame.md`) on the changed guide, the frame unchanged.

## Not in this ADR

- The auto-tuner, and the guide's tuning rules: no agent tuned (no real throws on the unit), so nothing here judges them.
- `forecast` in the guide's diagnosis (the second round: the agent judged it the best fit for "always about 0.1 over", the scale lagging about 1 s): a tuning rule, the owner's to write.
- A history of throws kept by the unit: the client keeps history (agent 1, by the owner's word).
- The web page's design, which agents do not read.
