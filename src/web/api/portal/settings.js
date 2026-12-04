// Settings (ADR-008): the unit's parts as a list, each opening its form drawn from the schema. On a phone the list,
// then a part's form in its place (#settings/scale); on a wide window the list beside the form, the first part open.
// Every setting a unit has is here: none is written into the page (features.md, rows 46 to 60). Where the page is
// is said once: the navigation marks the page, the list's row marks the part, so neither has a title of its own;
// only a part opened on a phone, where its row is not in view, has its name over it (web-ui-design, rule 16).

// The parts in the order a person sets a unit up; each one resource, but the motors, two under one name
const SETTINGS_PARTS = [
    {key: "calibration", label: "Calibration", paths: [], api: "/api/v1/calibration"},  // ADR-009 step 1
    {key: "scale", label: "Scale", paths: ["/api/v1/settings/scale"]},                  // features: 46 47
    {key: "charge", label: "Charge", paths: ["/api/v1/settings/charge"]},               // features: 49
    // features: 55 56
    {key: "motors", label: "Motors", paths: ["/api/v1/settings/motors/coarse", "/api/v1/settings/motors/fine"],
     titles: ["Coarse", "Fine"]},
    {key: "gate", label: "Servo gate", paths: ["/api/v1/settings/gate"], feature: "servo_gate"},    // features: 60
    {key: "leds", label: "Lights", paths: ["/api/v1/settings/leds"]},                   // features: 57
    {key: "display", label: "Display", paths: ["/api/v1/settings/display"]},            // features: 59 N4
    {key: "wifi", label: "Wi-Fi", paths: ["/api/v1/settings/wifi"]},                    // features: 53
    {key: "update", label: "Updates", paths: ["/api/v1/settings/update"]},              // features: N3
];

// Which of a part's resources is shown, by the switch at its top (the motors: Coarse or Fine), kept across a redraw
const partShown = {};

// features: 39
// What the unit carries, by its own report (the index's features: ADR-008, gate 2), read once: a part of a feature it
// does not carry is not drawn (features: N9)
let unitCarries = null;
// The paths the unit's index lists: a part with an API of its own (the calibration) is drawn only where the unit has it
let unitPaths = new Set();

async function readCarries() {
    if (unitCarries === null) {
        const index = await api("GET", "/api/v1");
        if (!index.ok) {
            return {};      // nothing kept: read again at the next visit, not a unit that carries nothing
        }
        unitCarries = Object.fromEntries((index.data.features || []).map((f) => [f.name, f.present]));
        unitPaths = new Set((index.data.resources || []).map((r) => r.path));
    }
    return unitCarries;
}

async function drawSettingsList(resources, chosen) {
    const list = element("nav", {class: "list", "aria-label": "Settings"});
    for (const part of SETTINGS_PARTS) {
        const present = part.paths.filter((path) => resources[path]);
        const listed = part.api ? unitPaths.has(part.api) : present.length > 0;
        if (!listed || (part.feature && unitCarries && unitCarries[part.feature] === false)) {
            continue;   // the unit does not carry it (ADR-005's report, gate 2): absent, not empty
        }
        const unsaved = present.some((path) => resources[path].saved === false);
        list.append(element("a", {href: `#settings/${part.key}`, class: part.key === chosen ? "row on" : "row"},
                            element("span", {}, part.label),
                            unsaved ? element("span", {class: "tag"}, "Not stored") : null,
                            element("span", {class: "chevron", "aria-hidden": "true"}, "›")));
    }
    return list;
}

// A part of more than one resource (the motors) shows one at a time, by a switch as the Trickler's
function drawSwitch(part, forms) {
    const shown = partShown[part.key] || 0;
    const buttons = part.titles.map((title, i) => element("button", {type: "button", role: "tab", class: i === shown ? "on" : "",
                                                                    "aria-selected": String(i === shown)}, title));
    buttons.forEach((button, i) => {
        button.onclick = () => {
            partShown[part.key] = i;
            buttons.forEach((b, j) => {
                b.classList.toggle("on", i === j);
                b.setAttribute("aria-selected", String(i === j));
            });
            forms.forEach((form, j) => {
                form.hidden = i !== j;
            });
        };
    });
    forms.forEach((form, j) => {
        form.hidden = j !== shown;
    });
    return element("div", {class: "seg", role: "tablist", "aria-label": part.label}, ...buttons);
}

// The gate moved now, beside its settings (features: 35 36 37): Open, Close, and how open it is, from the unit's own
// reading of it, never a value the page assumed. Shown as how open (0 to 100 %), as a person reads a gate; the API's
// ratio is how closed. Locked, and said why, while the gate is off in its settings. Its set-up by watching (ADR-020,
// gate 4) starts here: the walk, its steps in the job's sheet
const GATE_STEP = 0.1;
const GATE_WALK = "/api/v1/gate/walk";

function gateWalkJob() {
    return jobOf("gate_walk") || jobAt(GATE_WALK);
}

function followGateWalk(owner) {
    followSteps(gateWalkJob(), {owner, page: "settings", ended: () => pageShown === "settings" && route()});
}

// The walk or the plugs' check (ADR-020, gate 5) started, its steps followed in the sheet over the page
async function startGateWalk(part, follow) {
    const reply = await api("POST", `${GATE_WALK}/start`, {part});
    reply.ok ? follow() : refusal(reply, "Not started");
}

function drawGateControl() {
    const open = element("button", {class: "ghost", type: "button"}, "Open");
    const close = element("button", {class: "ghost", type: "button"}, "Close");
    const less = element("button", {class: "key", type: "button", "aria-label": "Less open"}, "−");
    const more = element("button", {class: "key", type: "button", "aria-label": "More open"}, "+");
    const shown = element("output", {class: "gate-open", "aria-live": "polite"}, "--");
    const walk = element("button", {class: "ghost", type: "button"}, "Set up by watching");
    const check = element("button", {class: "ghost", type: "button"}, "Check plugs");
    const line = element("p", {class: "field-help"});
    let ratio = null;
    const draw = (gate) => {
        const off = gate === null || gate.state === "disabled";
        ratio = off ? null : gate.ratio;
        shown.textContent = ratio === null ? "--" : `${Math.round((1 - ratio) * 100)} %`;
        [open, close, less, more, walk, check].forEach((button) => button.disabled = off);
        line.textContent = gate === null ? "Not read." :
            (off ? "Off: turn on Fitted below to move it or set it up." :
             (gate.state === "held" ? "Held where it was left: it moves again when set." : "Moves it now; nothing is stored."));
    };
    const refresh = async () => {
        const reply = await api("GET", "/api/v1/gate");
        draw(reply.ok ? reply.data : null);
    };
    const move = async (to) => {
        const reply = await api("PATCH", "/api/v1/gate", {ratio: Math.round(Math.min(Math.max(to, 0), 1) * 100) / 100});
        reply.ok ? draw(reply.data) : refusal(reply, "Not moved");
    };
    open.onclick = () => move(0);
    close.onclick = () => move(1);
    less.onclick = () => ratio !== null && move(ratio + GATE_STEP);
    more.onclick = () => ratio !== null && move(ratio - GATE_STEP);
    const card = element("div", {class: "fields gate-control"},
                         element("div", {class: "field"},
                                 element("label", {}, "How open"),
                                 element("div", {class: "stepper"}, less, shown, more),
                                 element("div", {class: "pair"}, open, close),
                                 line),
                         element("div", {class: "field"},
                                 element("div", {class: "pair"}, walk, check),
                                 element("p", {class: "field-help"},
                                         "Set up: each shutter's ends and the speeds, set by watching the gate move. " +
                                         "Check plugs: whether each servo is plugged in as its ends say.")));
    walk.onclick = () => startGateWalk("walk", () => followGateWalk(card));
    check.onclick = () => startGateWalk("check", () => followGateWalk(card));
    // A walk started at the unit or in another browser: its sheet here too
    watchJob("gate_walk", "settings", card, async () => {
        refresh();
        const reply = await api("GET", GATE_WALK);
        if (reply.ok && reply.data.state !== "idle") {
            followGateWalk(card);
        }
    });
    card.refresh = refresh;
    refresh();
    return card;
}

// --- The unit's job in a sheet: a job with steps (ADR-020, gate 3; job_steps.h), the calibration's parts today. The
// unit runs one job at a time, so one sheet serves them; each step is drawn from the unit's view, in its words

const jobPolls = {};            // by the path polled: {timer, owner (the view whose card the poll draws into), period}

function stopJobPoll(path) {
    const poll = jobPolls[path];
    if (poll && poll.timer !== null) {
        clearInterval(poll.timer);
    }
    delete jobPolls[path];
}

// A job started elsewhere (at the unit, in another browser) is seen by the stream's state, the unit's job (ADR-020,
// D4): a view of a job reads it again when its job starts or ends, never on a timer while the unit is idle. One a
// view's kind on a page (by its activity and page), the latest drawn; a view not on the page reads nothing
let unitActivity = null;
const jobWatchers = new Map();

function watchJob(activity, page, box, refresh) {
    jobWatchers.set(`${activity} ${page}`, {activity, box, refresh});
    if (unitActivity === activity) {
        setTimeout(() => box.isConnected && refresh(), 0);     // its job ran before the view was drawn
    }
}

onUnit("state", (state) => {
    if (state.activity === unitActivity) {
        return;
    }
    const was = unitActivity;
    unitActivity = state.activity;
    for (const watcher of jobWatchers.values()) {
        if (watcher.box.isConnected && (watcher.activity === unitActivity || watcher.activity === was)) {
            watcher.refresh();
        }
    }
});

function ownsJobPoll(path, box) {
    return Boolean(jobPolls[path]) && jobPolls[path].owner === box;
}

// The job's sheet: one dialog over the page while a job runs, a step at a time, its keys in fixed places at its foot
// (the owner, 2026-11-25: "a popup dialog for each calibration item (like a wizard)"). Esc does the step's way out
// (Cancel, Stop, Discard), never a silent close: a job ends only by its own keys, as at the unit
function jobSheet() {
    let sheet = document.getElementById("job-sheet");
    if (sheet === null) {
        sheet = element("dialog", {id: "job-sheet", class: "sheet wizard", "aria-labelledby": "job-sheet-title"});
        sheet.addEventListener("cancel", (event) => {
            event.preventDefault();
            const out = sheet.querySelector("[data-out]");
            if (out !== null) {
                out.click();
            }
        });
        // A browser may close it on Esc all the same (one with no click on the page yet): while its job runs it opens
        // again, so a step with no way out by Esc (the result) is not left unseen
        sheet.addEventListener("close", () => {
            if (sheet.dataset.running === "yes") {
                sheet.showModal();
            }
        });
        document.body.append(sheet);
    }
    return sheet;
}

// A step of a job (by its path) shown in the sheet, opened if it was not; or the sheet closed as that job ended, never
// over another job's step
function showJobSheet(path, title, card) {
    const sheet = jobSheet();
    sheet.replaceChildren(element("h2", {id: "job-sheet-title", class: "sheet-title"}, title), card);
    sheet.dataset.running = "yes";
    sheet.dataset.job = path;
    if (!sheet.open) {
        sheet.showModal();
    }
}

function hideJobSheet(path) {
    const sheet = jobSheet();
    if (sheet.dataset.job !== path) {
        return;
    }
    sheet.dataset.running = "";
    sheet.dataset.step = "";
    if (sheet.open) {
        sheet.close();
    }
}

// What changes within a step, drawn into the sheet's card in place, never by rebuilding it, so no key is replaced
// under a finger: each value by its element's data-live name; "bar" a width
function liveInto(values) {
    const sheet = jobSheet();
    for (const [name, value] of Object.entries(values)) {
        const at = sheet.querySelector(`[data-live="${name}"]`);
        if (at === null || value === undefined) {
            continue;
        }
        if (name === "bar") {
            at.style.width = value;
        } else if (name === "slider") {
            if (!at.dataset.held && at.value !== value) {
                at.value = value;
            }
        } else if (at.textContent !== value) {
            at.textContent = value;
        }
    }
}

// A step's key, and a step's way out, which Esc does too
function jobButton(text, kind, act) {
    return element("button", {class: kind, type: "button", onclick: act}, text);
}

function jobOut(text, kind, act) {
    const key = jobButton(text, kind, act);
    key.dataset.out = "";
    return key;
}

// The calibration's fill: half a turn from now asked while the key is held, more often than it takes to pour (a
// quarter second at the fill's 2 rev/s), so it pours steadily through a late reply; the unit extends a pour, never
// adds to it, so the tube stops within a quarter second of the release
const CALIBRATION = "/api/v1/calibration";
const POUR_TURNS = 0.5;
const POUR_EVERY_MS = 150;

// The fill's key: pours while it is held (a finger, the mouse, or Space and Enter), never after; a step that replaces
// it under the finger stops it too
function holdToPour() {
    const key = element("button", {class: "action ghost hold", type: "button"}, "Hold to dispense");
    let timer = null;
    const end = () => {
        if (timer !== null) {
            clearInterval(timer);
            timer = null;
        }
        key.classList.remove("held");
    };
    const pour = () => {
        if (!key.isConnected) {
            end();
            return;
        }
        api("POST", `${CALIBRATION}/pour`, {turns: POUR_TURNS});
    };
    const begin = (event) => {
        event.preventDefault();
        if (timer === null) {
            key.classList.add("held");
            pour();
            timer = setInterval(pour, POUR_EVERY_MS);
        }
    };
    key.addEventListener("pointerdown", begin);
    // A finger lifted or slid off the key, or the page left: the pour stops
    for (const name of ["pointerup", "pointercancel", "pointerleave", "blur"]) {
        key.addEventListener(name, end);
    }
    key.addEventListener("keydown", (event) => {
        if ((event.key === " " || event.key === "Enter") && !event.repeat) {
            begin(event);
        }
    });
    key.addEventListener("keyup", (event) => {
        if (event.key === " " || event.key === "Enter") {
            end();
        }
    });
    key.addEventListener("contextmenu", (event) => event.preventDefault());
    return key;
}

// An adjust with a range (the walk's ends): set at once by a slider, or a detent by − and +, as the knob turns it.
// One move asked at a time: the slider's latest place goes when the last is answered, so a drag never queues up
// requests on a unit with little memory. The slider follows the unit's figure, but not while a finger holds it
function rangeSlider(job, step) {
    const range = step.range;
    const input = element("input", {type: "range", min: range.min, max: range.max, step: range.step,
                                    value: step.figure || range.min, "data-live": "slider",
                                    "aria-label": step.title});
    const less = element("button", {class: "key", type: "button", "aria-label": "Less"}, "−");
    const more = element("button", {class: "key", type: "button", "aria-label": "More"}, "+");
    let asking = false;
    let wanted = null;
    const send = async () => {
        if (asking || wanted === null) {
            return;
        }
        asking = true;
        const to = wanted;
        wanted = null;
        const reply = await api("POST", `${job.path}/move`, to);
        asking = false;
        if (!reply.ok) {
            refusal(reply, "Not moved");
            return;
        }
        send();
    };
    const ask = (body) => {
        wanted = body;
        send();
    };
    input.addEventListener("input", () => ask({to: Number(input.value)}));
    for (const [name, held] of [["pointerdown", "yes"], ["pointerup", ""], ["pointercancel", ""]]) {
        input.addEventListener(name, () => { input.dataset.held = held; });
    }
    less.onclick = () => ask({steps: -1});
    more.onclick = () => ask({steps: 1});
    return element("div", {class: "stepper slider"}, less, input, more);
}

// A control (the walk's speeds): its action with its value now, and its settings' fields, each written live as it is
// changed, by the resource's own form controls; kept or put back by the step's keys
function stepControl(step, act) {
    const box = element("div", {class: "fields"});
    const action = element("div", {class: "field"},
                           jobButton(step.action.label, "ghost", () => act.answer(step.action.answer)),
                           element("p", {class: "field-help", "data-live": "action"}));
    box.append(action);
    const path = step.settings.path;
    Promise.all([resourceOf(path), api("GET", path)]).then(([resource, reply]) => {
        if (resource === null || !reply.ok) {
            box.append(element("p", {class: "hint"}, `Not read: ${reply.ok ? "no such settings" : refusalText(reply)}`));
            return;
        }
        for (const field of resource.fields.filter((f) => step.settings.fields.includes(f.name))) {
            box.append(fieldRow(path, field, reply.data[field.name], () => {}));
        }
    });
    return box;
}

// An adjust's key by its job: the turn of the knob at the unit is held here (the calibration's fill)
const STEP_ADJUST = {[CALIBRATION]: holdToPour};

// The unit's jobs, from its index (ADR-020, gate 3): each by its activity, with its title, word, path and whether it
// has steps; read once, and again when the unit starts afresh
let unitJobs = [];

async function readJobs() {
    const index = await api("GET", "/api/v1");
    if (index.ok) {
        unitJobs = index.data.jobs || [];
    }
}

function jobOf(activity) {
    return unitJobs.find((job) => job.activity === activity) || null;
}

function jobAt(path) {
    return unitJobs.find((job) => job.path === path) || {title: "", path, steps: true};
}

// The step's card, as the unit's view says it: its title, its lines (an ask's, or the line under a figure), the
// web's sentence, the figure, a result's lines, and its keys: the way out at the left, the answer at the right
function stepCard(job, view, act) {
    const step = view.step;
    const card = element("div", {class: "step-card", "aria-live": "polite"});
    if (step.title !== job.title) {
        card.append(element("div", {class: "status"}, element("span", {}, step.title)));      // the sheet's title says it
    }
    const figured = step.kind === "wait" || step.kind === "adjust";
    if (figured && step.figure !== null) {
        card.append(element("div", {class: "figure-line"},
                            element("span", {class: step.unit === "%" ? "figure short" : "figure", "data-live": "figure"}),
                            element("span", {class: "unit"}, step.unit || "")));
        if (step.unit === "%" && step.range === null) {
            card.append(element("div", {class: "bar"}, element("i", {"data-live": "bar"})));
        }
    }
    const lines = figured ? step.lines.slice(0, 1) : step.lines;
    if (figured) {
        card.append(element("p", {class: "field-help", "data-live": "line"}));
    } else if (lines.length) {
        card.append(element("p", {class: "step-lines"}, ...lines.flatMap((text, idx) =>
            idx ? [element("br"), text] : [text])));
    }
    if (step.help) {
        card.append(element("p", {class: "field-help"}, step.help));
    }
    if (step.kind === "adjust" && step.range !== null) {
        card.append(rangeSlider(job, step));
    } else if (step.kind === "adjust" && STEP_ADJUST[job.path]) {
        card.append(STEP_ADJUST[job.path]());
    }
    if (step.kind === "control") {
        card.append(stepControl(step, act));
    }
    if (step.kind === "choose") {
        // A row for each choice, its click the answer (the plugs' check's "Which way?")
        card.append(element("div", {class: "choices"}, ...step.choices.map((choice) =>
            jobButton(choice.label, "ghost", () => act.answer(choice.answer)))));
    }
    for (const row of step.rows) {
        card.append(row.bold ? element("h3", {class: "fields-title"}, row.label) : line(row.label, row.value));
    }
    if (step.note) {
        card.append(element("p", {class: "field-help"}, `${step.note}.`));
    }
    const keys = [];
    if (step.out !== null) {
        // A way out that loses what was set asks first, in the screen's words: a result's, which Esc does not take
        // (it is no way out there), and a step's that says so (the walk's), which Esc takes and so asks
        const asked = async () => {
            if (await confirmAction(step.discard, "", step.kind === "result" ? step.out : "Discard", "Cancel", true)) {
                act.stop();
            }
        };
        keys.push(step.kind === "result" ? jobButton(step.out, "ghost", asked) :
            jobOut(step.out, step.out === "Stop" ? "action halt" : "ghost", step.discard ? asked : act.stop));
    }
    if (step.key !== null) {
        keys.push(jobButton(step.key, "action go", () => act.answer(step.answer)));
    }
    card.append(element("div", {class: keys.length === 1 ? "pair one" : "pair"}, ...keys));
    return card;
}

// What changes within a step: its figure, the line under it, a share's bar, a range's slider, a control's action
function stepLive(step) {
    if (step.kind === "control") {
        return {action: step.action.value || ""};
    }
    if (step.kind !== "wait" && step.kind !== "adjust") {
        return {};
    }
    return {figure: step.figure || "", line: step.lines[0] || "",
            bar: step.unit === "%" && step.range === null ? `${step.figure}%` : undefined,
            slider: step.range !== null ? step.figure || undefined : undefined};
}

/*
 * A job with steps followed in the sheet over the page: its view read every half second while it runs, each step drawn
 * from it, built again only for a new step or new words. options.shows(view): whether this page shows it (a powder's
 * page, its own powder's); options.answered(word): after an answer was taken; options.ended(): once it has ended.
 * One follower a job: a later one takes it over
 */
function followSteps(job, options = {}) {
    const path = `${job.path}/view`;
    const owner = options.owner || document.body;
    const act = {
        answer: async (word) => {
            const reply = await api("POST", `${job.path}/answer`, {answer: word});
            if (!reply.ok) {
                refusal(reply, word === "save" ? "Not kept" : "Not done");
                return;
            }
            options.answered && options.answered(word);
            poll();
        },
        stop: async () => {
            const reply = await api("POST", `${job.path}/stop`, {});
            reply.ok ? poll() : refusal(reply, "Not stopped");
        },
    };
    const poll = async () => {
        if (!ownsJobPoll(path, owner) || (options.page && pageShown !== options.page)) {
            if (ownsJobPoll(path, owner)) {
                stopJobPoll(path);
                hideJobSheet(job.path);     // the page went from under it (the browser's Back): no sheet left frozen
            }
            return;
        }
        const reply = await api("GET", path);
        if (!reply.ok) {
            return;         // the link's banner says the unit was not reached; the sheet stays as it is
        }
        const view = reply.data;
        if (!view.running) {
            stopJobPoll(path);
            hideJobSheet(job.path);
            options.ended && options.ended();
            return;
        }
        if (view.step === null || (options.shows && !options.shows(view))) {
            hideJobSheet(job.path);
            return;
        }
        const sheet = jobSheet();
        const step = view.step;
        const words = JSON.stringify({...step, figure: null, lines: stepLive(step).line === undefined ? step.lines :
                                      null, action: step.action && step.action.label, part: view.part, of: view.of});
        if (sheet.dataset.job !== job.path || sheet.dataset.step !== words || !sheet.open) {
            showJobSheet(job.path, job.title, stepCard(job, view, act));
            sheet.dataset.step = words;
        }
        liveInto(stepLive(step));
    };
    if (!ownsJobPoll(path, owner)) {
        stopJobPoll(path);
        jobPolls[path] = {timer: setInterval(poll, 500), owner, period: 500};
        poll();
    }
}

const known = (value) => value !== null && value !== undefined;

// A weight is a number alone: the unit is the scale's, and the firmware assumes none (the owner, 2026-11-29). At the
// charge's decimal places, as every weight the page shows
function weightText(value, places) {
    return known(value) ? value.toFixed(places) : "Not done";
}

function msText(ms) {
    return known(ms) ? `${(ms / 1000).toFixed(2)} s` : "Not done";
}

function line(label, value) {
    return element("div", {class: "field inline"}, element("span", {}, label), element("output", {}, value));
}

// The page left: its poll ends, and its sheet with it, which nothing would follow or close
function stopCalibrationPoll() {
    stopJobPoll(`${CALIBRATION}/view`);
    hideJobSheet(CALIBRATION);
}

/*
 * The calibration's cards (ADR-009 step 1), its parts' steps in the job's sheet over the page (followSteps). In
 * Settings (no options): the cup's and the scale's cards with their records and Calibrate buttons, and where a powder
 * is calibrated. On a powder's page ({profile, page: "powders", start, saved}): start, the page's own button among the
 * powder's actions, which starts it and is off while any part runs; saved() once its records are kept, so its form
 * shows them. The sheet opens with a part's first step, and by itself while a part started elsewhere runs (on a
 * powder's page, that powder's), and closes when the part has ended
 */
function drawCalibration(options = {}) {
    const forPowder = options.profile !== undefined;
    const page = options.page || "settings";
    const box = element("div", {class: "calibration"});
    let drawnKey = null;                // the records and the state the cards were built for
    let places = 2;                     // the charge's decimal places, read with the records
    const follow = () => followSteps(jobAt(CALIBRATION), {
        owner: box, page,
        shows: (view) => !forPowder || (view.part === "powder" && view.of === options.profile),
        answered: (word) => word === "save" && options.saved && options.saved(),
        ended: () => refresh(),
    });
    const start = async (body) => {
        const reply = await api("POST", `${CALIBRATION}/start`, body);
        if (!reply.ok) {
            refusal(reply, "Not done");
            return;
        }
        draw(reply.data);
    };

    const cards = (cal) => {
        const busy = cal.state !== "idle";
        const startKey = (part, text) =>
            element("button", {class: "ghost", type: "button", disabled: busy, onclick: () => start({part})}, text);
        if (forPowder) {
            return [];          // its start is the page's own button (options.start)
        }
        const {cup, scale} = cal.records;
        const lag = scale.lag;
        const slot = (part, text) => element("div", {class: "field"}, startKey(part, text));
        return [
            element("div", {class: "fields"}, element("h3", {class: "fields-title"}, "Cup"),
                    line("Capacity", weightText(cup.capacity, places)),
                    slot("cup", "Calibrate the cup")),
            element("div", {class: "fields"}, element("h3", {class: "fields-title"}, "Scale"),
                    line("Settle time", msText(scale.settle_ms)),
                    line("Lag, slow flow", lag.length ? msText(lag[0].ms) : "Not done"),
                    line("Lag, fast flow", lag.length ? msText(lag[lag.length - 1].ms) : "Not done"),
                    slot("scale", "Calibrate the scale")),
            element("div", {class: "fields"}, element("h3", {class: "fields-title"}, "Powders"),
                    element("p", {class: "field-help"}, "A powder is calibrated from its own page."),
                    element("div", {class: "field"}, element("button", {class: "ghost", type: "button",
                                                                        onclick: () => { location.hash = "#powders"; }},
                                                             "Open Powders"))),
        ];
    };

    if (options.start) {
        options.start.onclick = () => start({part: "powder", profile: options.profile});
    }
    const draw = (cal) => {
        if (options.start) {
            options.start.disabled = cal.state !== "idle";
        }
        const key = JSON.stringify({state: cal.state, records: cal.records});
        if (key !== drawnKey) {
            drawnKey = key;
            box.replaceChildren(...cards(cal));
        }
        // A part running, started here, on the unit's screen or in another browser: its steps in the sheet
        if (cal.state !== "idle") {
            box.isConnected ? follow() : setTimeout(follow, 0);
        }
    };
    const refresh = async () => {
        if (pageShown !== page || (drawnKey !== null && !box.isConnected)) {
            return;
        }
        const [reply, charge] = await Promise.all([api("GET", CALIBRATION), api("GET", "/api/v1/settings/charge")]);
        if (charge.ok && charge.data.decimal_places) {
            places = charge.data.decimal_places;
        }
        if (reply.ok) {
            draw(reply.data);
        } else if (drawnKey === null) {
            box.replaceChildren(element("p", {class: "hint"}, `Not read: ${refusalText(reply)}`));
        }
        // A read that fails once something is shown keeps it: the link's banner says the unit was not reached
        return reply.ok;
    };
    box.ready = refresh();      // its first read (true when it was read), which the page waits for: the cards are shown
                                // with their records
    watchJob("calibration", page, box, refresh);        // a part started elsewhere, seen by the stream (D4)
    return box;
}

async function drawSettingsPart(key, hooks) {
    const part = SETTINGS_PARTS.find((p) => p.key === key);
    const pane = element("section", {class: "detail"},
                         element("a", {href: "#settings", class: "back"}, "‹ Settings"),
                         element("h2", {}, part.label));
    // The calibration read with the forms and shown with them, never filled in after them (what is under it would move)
    const calibration = key === "calibration" ? drawCalibration() : null;
    const forms = [];
    let failed = false;
    for (const path of part.paths) {
        const reply = await api("GET", path);
        failed ||= !reply.ok;
        forms.push(reply.ok ? await drawForm(path, reply.data, hooks)
                            : element("p", {class: "hint"}, `Not read: ${refusalText(reply)}`));
    }
    if (part.titles) {
        pane.append(drawSwitch(part, forms));
    }
    if (calibration !== null) {
        failed ||= !await calibration.ready;
        pane.append(calibration);
    }
    pane.failed = failed;       // a part read again that failed is not shown: the one shown stays
    if (key === "gate") {
        // The gate's actions with its resource (README, "Handed on by ADR-010"); its Fitted, below, changes them
        const control = drawGateControl();
        hooks.also = () => control.refresh();
        pane.append(control);
    }
    pane.append(...forms);
    return pane;
}

// features: N8
// Another client's write, or the screen's, shown here as it happens (gate 3: every client echoes the unit)
onUnit("event", (event) => {
    if (pageShown !== "settings" || event.source !== "setting") {
        return;
    }
    const page = $("page-settings");
    if (page.contains(document.activeElement) && document.activeElement.matches("input, select, textarea")) {
        return;     // a value being typed is never taken away; its save shows the unit's
    }
    route();
});

onUnit("afresh", () => pageShown === "settings" && route());

PAGES.settings = {
    drawing: 0,
    async enter(rest) {
        const page = $("page-settings");
        const drawing = ++this.drawing;     // the latest read alone is shown: one that ends after a newer is dropped
        await readCarries();
        const all = await api("GET", "/api/v1/settings");
        const resources = all.ok ? all.data.resources : {};
        let key = SETTINGS_PARTS.some((p) => p.key === rest) ? rest : null;
        if (key === null && SPLIT.matches) {
            // Side by side, an empty pane says nothing: the first part the unit carries is open
            const first = SETTINGS_PARTS.find((p) => p.paths.some((path) => resources[path]));
            key = first ? first.key : null;
        }
        const master = element("div", {class: "master"}, await drawSettingsList(resources, key));
        if (drawing !== this.drawing) {
            return;
        }
        // The part shown, read again (another client's write, a calibration kept): it stays as it is until the new is
        // read whole, then the two are swapped, so nothing goes blank or moves meanwhile (web-ui-design, rule 17). A part
        // newly asked for replaces the last at once, the list first, the part when it is read
        const again = key !== null && page.dataset.key === key;
        if (again && !all.ok) {
            return;             // what is shown stays; the link's banner says the unit was not reached (rule 9)
        }
        const show = (...parts) => {
            page.dataset.open = key ? "part" : "list";
            page.dataset.key = key || "";
            page.replaceChildren(...parts);
        };
        if (!again) {
            show(master);
        }
        if (key) {
            // A change shows in the list at once: its row's "Not stored" from the write's own reply, nothing read again
            const hooks = {
                changed: (values, path) => {
                    resources[path].saved = values.saved;   // a part of two (the motors) is not stored while either is not
                    drawSettingsList(resources, key).then((list) => master.replaceChildren(list));
                    if (hooks.also) {
                        hooks.also();
                    }
                },
                reload: () => route(),
            };
            const part = await drawSettingsPart(key, hooks);
            if (drawing !== this.drawing || (again && part.failed)) {
                return;
            }
            again ? show(master, part) : page.append(part);
        }
    },
    leave() {
        stopCalibrationPoll();
    },
};
