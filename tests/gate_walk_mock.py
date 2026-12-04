"""ADR-020's walk on the stand-in (`web_test.py`): the servo gate set up by watching it, as gate_walk.c answers it.

The firmware's job (gate 4) is played by the stand-in's clock, so the web's sheet is designed and checked on it with no
unit and no servo. Its words are the firmware's own tables (`web_test_steps.json`, made by the PC build and checked
against it by `host_test.py`); its replies have the unit's shape (api_v1.md, the gate's walk):

- `GET /api/v1/gate/walk`: `state` (idle, starting, running: the stand-in begins at once), `part`, `step`, `by`, `positions` (each shutter's position now,
  null while the servos are let go), `trying` (`{"round", "of"}` while the gate opens and closes, else null);
- `GET /api/v1/gate/walk/view`: the step as the screen shows it;
- `POST /api/v1/gate/walk/start` `{}` or `{"part": "walk"|"check"}`: refused while the gate is not fitted, and while a
  job runs. The check (gate 5): both shutters a little toward closed, then "which way?"; Swap exchanges the stored ends;
- `POST /api/v1/gate/walk/answer` `{"answer": ...}`, the step's own (`continue`, `keep`, `try`, `save`; the check's
  `closed`, `opened`, `differ`, `done`, `swap`, `set_up`);
- `POST /api/v1/gate/walk/move` `{"to"}` (the web's slider) or `{"steps"}` (its − and +, the knob's detents): the
  moving shutter asked to a position, which it follows at FOLLOW_PER_S, so a drag never snaps it;
- `POST /api/v1/gate/walk/stop`: the settings it wrote put back as it found them, the servos let go where they are.

**The walk holds nothing of its own** (the README, "One life cycle"): each end kept is written into the settings, live;
the speeds are the settings' own fields; Save is the settings' save; a way out puts back what it found at its start.

**A position is the servo's, 0 to 100 % of its travel** (the owner, 2026-12-04): 0 % the shortest pulse, 0.40 ms, 100 %
the longest, 2.60 ms. The EEPROM keeps each end as a share of the 20 ms period; the settings' table converts it.
`position_interface()` turns a recording made before gate 4 (`shutter0_close_duty`...) into what the unit answers now.
"""

import json
from pathlib import Path

PATH = "/api/v1/gate/walk"
SETTINGS = "/api/v1/settings/gate"
STEPS = json.loads((Path(__file__).resolve().parent / "web_test_steps.json").read_text(encoding="utf-8"))["gate_walk"]
ENDS = ("shutter0_close", "shutter0_open", "shutter1_close", "shutter1_open")
DUTY_MIN, DUTY_RANGE = 0.02, 0.11   # what the EEPROM keeps: 0.40 to 2.60 ms of the 20 ms period
DETENT = 0.5                        # GATE_WALK_DETENT
FOLLOW_PER_S = 25.0                 # GATE_FOLLOW_PER_S: the whole travel in 4 s
TRY_ROUNDS = 3                      # GATE_WALK_TRY_ROUNDS
TRY_HOLD_S = 0.5                    # GATE_WALK_TRY_HOLD_MS
FLOWS = {flow["name"]: flow for flow in STEPS["flows"]}
# Every answer a step of either part takes, each once, in the order the steps give them
ANSWERS = list(dict.fromkeys(word for flow in STEPS["flows"] for step in flow["steps"]
                             for word in (step["answer"], step["action_answer"],
                                          *(choice["answer"] for choice in step["choices"] or []))
                             if word))
STEP_NAMES = [step["name"] for step in FLOWS["walk"]["steps"]]
CHECK_MOVE_S = 1.5                  # the check's move and its hold before the servos are let go


def error(code, message):
    return {"error": {"code": code, "message": message}}


def position_of(duty):
    """The interface's position, 0 to 100 %, of a stored share of the period."""
    return round((duty - DUTY_MIN) / DUTY_RANGE * 100.0, 1)


def position_interface(replies):
    """
    A recording made before gate 4 as the unit gives it now: each end a position by a name of its own, the speeds'
    short unit; the walk's paths in the index. A recording made since is left as it is.

    Args:
        replies: the recording, path to reply, changed in place.
    """
    settings = replies[SETTINGS]
    if f"{ENDS[0]}_duty" not in settings:
        return
    for end in ENDS:
        settings[f"{end}_position"] = position_of(settings.pop(f"{end}_duty"))
    resource = next(r for r in replies["/api/v1/schema"]["resources"] if r["path"] == SETTINGS)
    for field in resource["fields"]:
        if field["name"].endswith("_duty"):
            field.update(name=field["name"].replace("_duty", "_position"), group="Servo position",
                         unit="% of the servo's travel", short_unit="%", min=0, max=100, edit_step=DETENT)
        elif field["name"].endswith("_speed_per_s"):
            field.update(short_unit="/s", edit_step=DETENT)
    for path in (PATH, f"{PATH}/view"):
        replies["/api/v1"]["resources"].append({"path": path, "methods": ["GET"], "about": "the gate's walk"})
    actions = replies["/api/v1/schema"]["actions"]
    # Its parts and answers from the firmware's own tables, so they follow it
    parts = [{"value": flow["name"]} for flow in STEPS["flows"]]
    for verb, fields in (("start", [{"name": "part", "type": "choice", "choices": parts, "required": False}]),
                         ("answer", [{"name": "answer", "type": "choice", "required": True,
                                      "choices": [{"value": word} for word in ANSWERS]}]),
                         ("move", [{"name": "to", "type": "number", "min": 0, "max": 100, "required": False},
                                   {"name": "steps", "type": "integer", "required": False}]),
                         ("stop", [])):
        actions.append({"method": "POST", "path": f"{PATH}/{verb}", "fields": fields, "kind": "job"})


class GateWalkMock:
    """The walk, moved on by the stand-in's clock, answered as the unit answers."""

    def __init__(self, now_ms, settings, write, store, busy):
        """
        Args:
            now_ms: the stand-in's clock, in milliseconds.
            settings: settings/gate's live values, read at each call.
            write: settings/gate written, live (values by name), as any write.
            store: settings/gate stored.
            busy: whether another job runs.
        """
        self.now_ms = now_ms
        self.settings = settings
        self.write_settings = write
        self.store = store
        self.busy = busy
        self.job = None

    # --- the shutters

    def move_on(self):
        """What the clock does: each shutter toward what it was asked, at the follow's speed; a try's rounds."""
        job = self.job
        if job is None:
            return
        now = self.now_ms()
        elapsed = (now - job["moved_ms"]) / 1000.0
        job["moved_ms"] = now
        if job["positions"] is not None:
            for shutter in (0, 1):
                at, to = job["positions"][shutter], job["targets"][shutter]
                reach = FOLLOW_PER_S * elapsed if job["follow"] else abs(to - at)
                job["positions"][shutter] = to if abs(to - at) <= reach else at + reach * (1 if to > at else -1)
        if job["part"] == "check" and job["step"] == "moving" and now - job["since_ms"] >= CHECK_MOVE_S * 1000:
            job.update(step="which", positions=None)       # let go: the person says which way they went
        if job["trying"]:
            rounds = (now - job["try_ms"]) / 1000.0 / (2 * TRY_HOLD_S + 2 * self.travel_s())
            job["round"] = int(rounds) + 1
            if job["round"] > TRY_ROUNDS:
                job["trying"] = False
                job["round"] = 0

    def travel_s(self):
        """How long the gate takes to open and close once, at the settings' speeds (ratio a second)."""
        speeds = self.settings()
        return 1.0 / max(speeds["close_speed_per_s"], 0.01) / 2 + 1.0 / max(speeds["open_speed_per_s"], 0.01) / 2

    def end_shutter(self):
        step = self.job["step"]
        return ENDS.index(step) // 2 if step in ENDS and self.job["part"] == "walk" else None

    def middles(self):
        values = self.settings()
        return [(values[f"shutter{s}_close_position"] + values[f"shutter{s}_open_position"]) / 2 for s in (0, 1)]

    # --- the replies

    def reply(self):
        """GET's reply."""
        self.move_on()
        job = self.job or {}
        positions = job.get("positions")
        return {"state": "running" if self.job else "idle", "part": job.get("part"),
                "step": job.get("step"), "by": "api" if self.job else None,
                "positions": [round(p, 1) for p in positions] if positions is not None else None,
                "trying": {"round": job["round"], "of": TRY_ROUNDS} if job.get("trying") else None}

    def view(self):
        """GET .../view's reply: the step as the screen shows it, from the firmware's tables."""
        self.move_on()
        job = self.job
        if job is None:
            return {"running": False, "part": None, "of": None, "step": None}
        step = next(step for step in FLOWS[job["part"]]["steps"] if step["name"] == job["step"])
        shutter = self.end_shutter()
        figure = f"{job['positions'][shutter]:.1f}" if shutter is not None else None
        value = f"{job['round']} of {TRY_ROUNDS}" if job["step"] == "speeds" and job.get("trying") else None
        return {"running": True, "part": job["part"], "of": None, "step": {
            "name": step["name"], "kind": step["kind"], "title": step["title"] or STEPS["title"],
            "lines": step["lines"], "figure": figure, "unit": "%" if shutter is not None else None, "rows": [],
            "note": None, "out": step["out"], "key": step["key"], "answer": step["answer"], "help": step["help"],
            "range": step["range"],
            "action": {"label": step["action"], "answer": step["action_answer"], "value": value}
            if step["action"] else None,
            "settings": {"path": f"/api/v1/{step['path']}", "fields": step["fields"]} if step["path"] else None,
            "choices": step["choices"] or None,
            "discard": STEPS["discard"] if step["out_asks"] else None}}

    def get(self, path):
        if path == f"{PATH}/view":
            return 200, self.view()
        if path != PATH:
            return 404, error("not_found", "no such path on this build")
        return 200, self.reply()

    # --- the writes

    def write(self, method, path, body):
        """A start, an answer, a move or a stop, refused as the unit refuses them."""
        self.move_on()
        if method != "POST":
            return 405, error("method_not_allowed", "not on this path")
        if path == f"{PATH}/start":
            if body.get("part", "walk") not in FLOWS:
                return 400, error("not_a_choice", "part is walk or check")
            if not self.settings()["enable"]:
                return 409, error("gate_disabled", "the gate is off in its settings: turn on enable first")
            if self.job is not None or self.busy():
                return 409, error("busy", "another job runs, a start is asked already, or a person has a screen open "
                                          "at the unit")
            self.job = {"part": body.get("part", "walk"), "step": "by_hand", "since_ms": self.now_ms(), "positions": None, "targets": [0.0, 0.0], "follow": False,
                        "moved_ms": self.now_ms(), "trying": False, "round": 0,
                        "found": {name: value for name, value in self.settings().items() if name != "saved"}}
            return 202, self.reply()
        if path == f"{PATH}/stop":
            stopped = self.job is not None
            if stopped and self.job["part"] == "walk":
                self.write_settings(self.job["found"])          # put back as found, the servos let go where they are
            self.job = None                                     # a check's swap was stored: nothing to put back
            return (202 if stopped else 200), self.reply()
        if self.job is None:
            return 409, error("not_running", "the gate is not being set up: start it first")
        job = self.job
        if path == f"{PATH}/move":
            shutter = self.end_shutter()
            if ("to" in body) == ("steps" in body):
                return 400, error("wrong_type", "give to, a position, or steps, detents: one of them")
            if shutter is None:
                return 409, error("not_now", "a shutter is moved only while its end is being set")
            at = job["positions"][shutter]
            to = body["to"] if "to" in body else at + body["steps"] * DETENT
            job["targets"][shutter] = min(100.0, max(0.0, to))
            job["follow"] = True
            return 200, self.reply()
        if path == f"{PATH}/answer":
            answer = body.get("answer")
            step = next(step for step in FLOWS[job["part"]]["steps"] if step["name"] == job["step"])
            if answer not in (step["answer"], step["action_answer"], *(c["answer"] for c in step["choices"])):
                return 409, error("not_now", "not an answer at this step: read its view")
            if job["part"] == "check":
                return self.check_answer(answer)
            if job["step"] == "by_hand":
                # The first pulse at the middle of each shutter's ends: set at once, no follow
                values = self.settings()
                middles = [(values[f"shutter{s}_close_position"] + values[f"shutter{s}_open_position"]) / 2 for s in (0, 1)]
                job.update(positions=list(middles), targets=list(middles), follow=False)
            elif job["step"] in ENDS:
                shutter = self.end_shutter()
                job["targets"][shutter] = job["positions"][shutter]      # it stops where it is
                self.write_settings({f"{job['step']}_position": round(job["positions"][shutter], 1)})
            elif answer == "try":
                job.update(trying=True, try_ms=self.now_ms(), round=1)
                return 200, self.reply()
            else:
                self.store()
                self.job = None
                return 200, self.reply()
            job["step"] = STEP_NAMES[STEP_NAMES.index(job["step"]) + 1]
            if job["step"] == "speeds":
                job.update(trying=True, try_ms=self.now_ms(), round=1)
            return 200, self.reply()
        return 405, error("method_not_allowed", "not on this path")

    def check_answer(self, answer):
        """The plugs' check moved on by an answer, as gate_walk.c's check() does."""
        job = self.job
        if answer == "continue":
            middles = self.middles()
            closed = [self.settings()[f"shutter{s}_close_position"] for s in (0, 1)]
            job.update(step="moving", since_ms=self.now_ms(), positions=list(middles), follow=True,
                       targets=[m + (c - m) * 0.25 for m, c in zip(middles, closed)])
        elif answer in ("closed", "opened", "differ"):
            job["step"] = {"closed": "match", "opened": "swapped", "differ": "differ"}[answer]
        elif answer == "swap":
            values = self.settings()
            self.write_settings({f"shutter{s}_{end}_position": values[f"shutter{1 - s}_{end}_position"]
                                 for s in (0, 1) for end in ("close", "open")})
            self.store()
            job.update(step="by_hand", positions=None)
        elif answer == "set_up":
            job.update(part="walk", step="by_hand", positions=None,
                       found={name: value for name, value in self.settings().items() if name != "saved"})
        else:
            self.job = None                                  # done
        return 200, self.reply()
