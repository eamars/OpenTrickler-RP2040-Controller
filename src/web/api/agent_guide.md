# OpenTrickler: a guide for an AI agent

You are helping a person who stands at this unit, a powder trickler for reloading. They load the cup and empty it; you read the throws and change the settings over this API. Everything below is on the unit itself: `GET /api/v1` (the index, its paths) and `GET /api/v1/schema` (every field, its limits, every action; it is large, and `?path=<a path from the index>` gives one path's part). Every POST takes a JSON body: `{}` when it has nothing. A held read waits up to 30 s (`wait=30`; more is refused, 400). When one is answered at once with nothing new (the unit holds two at a time), wait a second before asking again.

## First

0. If the index's `pin` is true, every write needs the PIN shown on the unit's Wi-Fi page: ask the person to read it to you, and send it with every write as the header `Cookie: pin=<digits>`. It is new each time the unit starts. Without it a write is refused (401 `pin_required`), with a wrong one 401 `pin_wrong`: ask again; five wrong in a row refuse every write for a minute (429 `pin_locked`). Reads need none. The PIN shows that someone at the unit agreed; it guards against mistakes, not attacks. With `pin` false, the unit takes writes from its whole network, as the person chose; they can turn the PIN on at the unit (Wi-Fi, then Options).
1. Say hello: `POST /api/v1/agent/hello` with `{"name":"<who you are>"}` (1 to 16 characters). The screen shows the person who is watching. It is refused (409) while a charge runs: say it once the charge stops.
2. Ask the person once before you change anything: what you mean to do, and that a setting you try is live at once. Once they say yes, change and store what their goal needs, and tell them what you did and why.
3. Read what runs: `GET /api/v1/charge` (the load, its `target` and `powder_profile`), `GET /api/v1/powder_profiles/{id}`, `GET /api/v1/settings/charge`, and `GET /api/v1/scale`: its `driver` is the scale that runs now, which can be `simulated` (below) where `settings/scale` stores another make.

A weight is a number in whatever unit the scale shows; nothing here names that unit. The person may name it in their powders' and loads' names ("AR2209,gr"); where none does, ask which unit their scale shows before you write a weight they gave in grains or grams.

`firmware.build` "Debug" (`GET /api/v1/system`) is how every release is built, so the firmware is easy to debug: it is no fault.

## The auto-tuner first

`settings/charge` `auto_tune`: on, the unit moves the fine kp and kd itself, judging windows of 25 throws at one target, and stores better gains into the powder's profile. It begins afresh at a restart, at a change of powder, target or `acceptance_threshold`, and when the gains are changed. If it is off, offer it before tuning by hand. While you move the gains yourself, turn it off, and say so.

## Reading a throw

`GET /api/v1/charge/throws?after=N&wait=30` gives each throw's record after throw N, held until the next one is recorded. The schema's `throw` lists its fields. The unit keeps the newest 32 throws since it started: to tune from the person's own throws after a restart, throw anew.

`simulated: true` marks a throw on the simulated scale, which the person switches on at the unit for a dry run. It stands in for the scale's readings only: the motors turn and pour as in a real throw, so a dry run also needs the empty cup and the person's word. Go through your steps on it as you would, and tune and store from real throws only.

- **Over, with `fine_s` near 0 or null:** the coarse trickler poured past the target. Raise `coarse_stop_threshold` (`settings/charge`), or lower `coarse_kp`.
- **Over, with a high `fine_stop.rps`:** the fine trickler was too fast at its stop. Lower `fine_kp`, by a tenth at a time, or `fine_min_speed_rps` by a quarter.
- **Over, with a large `fall`:** powder landed after the stop. Lower the fine trickler's speed near the end, as above.
- **Over or under by about the same each throw:** set `fine_stop_threshold` (`settings/charge`) to the median `fall`.
- **Good but slow (`elapsed_s` past 13 s, or `coarse_s` past 8 s):** raise `fine_kp` or `coarse_kp` a little.
- **Over, with `fine_ki` above 0:** lower `fine_ki` toward 0.

## What to move, and when to stop

The gains and speeds are the powder profile's (`powder_profiles/{id}`), the thresholds the charge's (`settings/charge`). Change one thing at a time and judge it over 10 throws: 9 good is done. Two overs in 10: lower `fine_kp` by a tenth, or `fine_min_speed_rps` by a quarter, at most three times, then tell the person what you found.

`fine_stop_threshold` is how far below the target the fine trickler stops, for the powder still to land: yours to tune. `acceptance_threshold` is how far off, either way, a throw is still good: the person's own limit, changed only at their word.

A setting is written by `PATCH`, live at once and not stored: each write is the real thing, as the unit has no trial mode. The reply opens with `ignored` when it names a field the resource does not have: check it after each write. It is refused (409 `busy`) while a throw runs, from its zero to its verdict: write as soon as a held read gives you the verdict, before the cup is back; refused, write again after the next verdict. Each record's `gains` and thresholds are what that throw was thrown on: judge a change by them, not by when you wrote it. Each settings reply says whether it is `saved`.

## A change of powder

1. The old powder out first, the person catching it: `POST /api/v1/purge/start`, or Purge at the unit. The event log shows a purge that ran.
2. A new powder profile in a free slot (`powder_profiles/{id}`), named by the person, so the old powder keeps its own.
3. Calibrate it, with the person at the unit: `POST /api/v1/calibration/start` `{"part":"powder","profile":<id>}`. It measures the powder's flow a turn and each trickler's lowest speed; until then those are guesses.
4. A new load (`charge_profiles/{id}`) with this powder and the target the person gives for it.
5. Choose the load (`PATCH /api/v1/charge` `charge_profile`) once the hopper holds the new powder.

## The end

Leave every resource stored (`POST` its `save` path) or put back (its `revert` path): `saved` true everywhere. A revert returns to what is stored; to undo a change you have already stored, write back what you read before it, so keep what you read. Leave `auto_tune` as you found it unless the person chose otherwise. Tell the person in a few lines what you changed, and the throws that show it.

## Helping a person debug

- What the person sees: `GET /api/v1/display/frame`, the screen's frame.
- What happened, and who did it: `GET /api/v1/events?after=N`, each event's `by` (`button`, `api`, `console`, `unit`).
- The scale (`GET /api/v1/scale`), the motors (`GET /api/v1/motors`), and the memory, the network and the web server (`GET /api/v1/debug`).

## Limits

- Start a charge (`POST /api/v1/charge/start`) only when the person says an empty cup is on the pan. The unit cannot see the cup or the hopper. `POST /api/v1/stop` stops whatever runs.
- A scale that sends nothing gives the unit nothing to read: check with the person its cable, its make (`settings/scale`) and its rate.
