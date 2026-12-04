// The Trickler (ADR-008): the charge and the purge, a switch between them, each view the height of the screen.
// features: 32
const PURGE_RESEND_MS = 2000;   // a purge's speed lasts 5 s on the unit: a page that goes leaves no motor turning
const PURGE_STEP = 0.5;
const PURGE_MAX = 5;
const TARGET_SETTLE_MS = 800;   // the target stored this long after the last press of its keys

let charge = null;
let targetTimer = null;         // a target stepped, waiting to be stored
let purge = null;
let decimals = 2;
let purgeSpeed = 0;
let purgeTimer = null;
let listsRead = false;          // the loads' and the powders' lists read: Start throws the load the list shows

// The screen's job titles, word for word (charge_state_text() in menu_nav.c)
const STATUS = {idle: "Ready", starting: "Starting", zeroing: "Zeroing", charging: "Charging",
                waiting_for_cup_removal: "Lift the cup", waiting_for_cup_return: "Return the cup", fault: "Fault"};
const VERDICT = {good: "Good", under: "Under", over: "Over"};
// Why a charge ended on a fault (last.reason), in the screen's words for it (charge_mode.c); "fault" alone has none
const FAULT = {scale_no_reading: "Scale: no reading", scale_unsteady: "Scale: unsteady",
               scale_unreliable: "Scale: unreliable", driver_fault: "Motor driver"};

function shown(value) {
    return value === null || value === undefined ? "---" : Number(value).toFixed(decimals);
}

function renderCharge() {
    if (charge === null) {
        return;
    }
    const running = charge.state !== "idle" && charge.state !== "fault";
    $("weight").textContent = shown(charge.weight);
    const share = charge.target && charge.weight ? Math.min(Math.max(charge.weight / charge.target, 0), 1) : 0;
    $("ring").style.strokeDashoffset = String(1000 * (1 - share));
    $("ring").style.visibility = share > 0 ? "visible" : "hidden";  // a round end at nought is drawn as a dot
    $("bar").style.width = `${share * 100}%`;
    // The chosen load's target, or none: a target being typed or stepped is never taken away
    if (document.activeElement !== $("target") && targetTimer === null) {
        $("target").value = charge.target === null ? "" : Number(charge.target).toFixed(decimals);
    }
    if (document.activeElement !== $("powder")) {
        $("powder").value = String(charge.powder_profile);
    }
    if (document.activeElement !== $("load")) {
        $("load").value = String(charge.charge_profile);
    }
    // What to throw is locked while it is thrown: the field and its keys alike
    $("load").disabled = running;
    $("powder").disabled = running;
    $("target").disabled = running;
    document.querySelectorAll("[data-step]").forEach((key) => key.disabled = running);
    // While the throw waits for zero, a zero puts right a drift the scale crept by (ADR-019, gate 3), and the unit
    // refuses one past it. Once it pours, or waits for the cup, a zero would start a throw on whatever is on the pan
    $("zero").disabled = running && !["starting", "zeroing"].includes(charge.state);
    // In a fault the charge waits to be acknowledged, as at the screen: its stop, said OK, in Start's place
    const fault = charge.state === "fault";
    $("start").hidden = running || fault;
    $("start").disabled = !listsRead;
    $("stop").hidden = !running && !fault;
    $("stop").textContent = fault ? "OK" : "Stop";

    // Colour only where it means something (web-ui-design, rule 5): not ready, then the throw's verdict
    const result = charge.last && charge.last.result;
    const afterThrow = charge.state === "waiting_for_cup_removal" || (!running && result in VERDICT);
    let mood = "normal";
    let status = STATUS[charge.state] || charge.state;
    if (fault) {
        mood = "over";
        const reason = charge.last && FAULT[charge.last.reason];
        status = reason ? `Fault: ${reason}` : STATUS.fault;
    } else if (afterThrow && result in VERDICT) {
        // The verdict is the cup's while it waits on the pan, in its colour; after that it is the last throw's, said
        // so, with no colour. A simulated throw's says so: its weight was never the cup's (ADR-024)
        const simulated = charge.last.simulated ? ", simulated" : "";
        if (charge.state === "waiting_for_cup_removal") {
            mood = result;
            status = `${VERDICT[result]}${simulated}: lift the cup`;
        } else {
            status = `Throw ${charge.last.throw}: ${VERDICT[result]}${simulated}`;
        }
    } else if (["starting", "zeroing", "waiting_for_cup_return"].includes(charge.state)) {
        mood = "not-ready";
    }
    $("panel").dataset.mood = mood;
    $("status").textContent = status;
    // The time is the current charge's: shown while it runs and with its verdict, not a past one's while Ready
    const timed = (running || afterThrow) && typeof charge.elapsed_s === "number";
    $("elapsed").hidden = !timed;
    $("elapsed").textContent = timed ? `${charge.elapsed_s.toFixed(2)} s` : "";
}

function purgeRunning() {
    return purge !== null && (purge.state === "running" || purge.state === "starting");
}

// The purge's speed is the unit's, shown or not: the resend keeps what the unit runs at, never this page's old speed
// over a speed set at the screen (echo). A purge that ended ends the resend
function followPurge() {
    if (purgeRunning() && typeof purge.speed_rps === "number") {
        purgeSpeed = purge.speed_rps;
    }
    if (!purgeRunning() && purgeTimer !== null) {
        clearInterval(purgeTimer);
        purgeTimer = null;
        purgeSpeed = 0;
    }
}

function renderPurge() {
    if (purge === null) {
        return;
    }
    followPurge();
    const running = purgeRunning();
    const fault = purge.state === "fault";
    // The speed's keys either side of the speed, while a purge runs; the line on what a purge does, before it does
    document.querySelectorAll("[data-speed]").forEach((key) => key.hidden = !running);
    $("purge-hint").hidden = running;
    // In a fault the purge waits to be acknowledged: its stop, said OK, in Start's place
    $("purge-start").hidden = running || fault;
    $("purge-stop").hidden = !running && !fault;
    $("purge-stop").textContent = fault ? "OK" : "Stop purge";
    $("speed").textContent = purgeSpeed.toFixed(1);
    $("purge-status").textContent = fault ? "Fault" : (running ? "Running" : "Ready");
    $("purge-panel").dataset.mood = fault ? "over" : "normal";
}

// The switch at the Trickler's top: the job that runs is the view shown, and the other cannot be chosen
let view = "charge";

function show(wanted) {
    view = wanted;
    for (const name of ["charge", "purge"]) {
        $(name === "charge" ? "panel" : "purge-panel").hidden = name !== view;
        $(`seg-${name}`).classList.toggle("on", name === view);
        $(`seg-${name}`).setAttribute("aria-selected", String(name === view));
    }
}

function renderSwitch() {
    const charging = charge !== null && charge.state !== "idle" && charge.state !== "fault";
    const purging = purge !== null && (purge.state === "running" || purge.state === "starting");
    $("seg-purge").disabled = charging;
    $("seg-charge").disabled = purging;
    if (charging && view !== "charge") {
        show("charge");
    } else if (purging && view !== "purge") {
        show("purge");
    }
}

// The loads' and the powders' names, into their lists: Start waits for both, so it never throws a load the list
// does not show (an empty list read as load 0)
async function readLists() {
    const [loads, powders] = await Promise.all([api("GET", "/api/v1/charge_profiles"),
                                                api("GET", "/api/v1/powder_profiles")]);
    for (const [list, select] of [[loads, $("load")], [powders, $("powder")]]) {
        if (list.ok) {
            const chosen = select.value;
            select.replaceChildren(...list.data.profiles.map((p) => new Option(p.name, p.id)));
            select.value = chosen;
        }
    }
    listsRead = loads.ok && powders.ok;
}

// features: 28
async function poll() {
    if (!listsRead) {
        await readLists();
    }
    const [c, p] = await Promise.all([api("GET", "/api/v1/charge"), api("GET", "/api/v1/purge")]);
    if (c.ok) {
        charge = c.data;
        renderCharge();
    }
    if (p.ok) {
        purge = p.data;
        renderPurge();
    }
    renderSwitch();
}

// The unit's state as it changes, from the event stream (gate 3), in place of a read every 500 ms: drawn while shown
let tricklerShown = false;
onUnit("state", (state) => {
    purge = state.purge;
    if (!tricklerShown) {
        followPurge();
        return;
    }
    charge = state.charge;
    renderCharge();
    renderPurge();
    renderSwitch();
});

// Something missed (a restart, a long gap): read again what is shown
onUnit("afresh", () => tricklerShown && poll());

function startPolling() {
    tricklerShown = true;
    poll();
}

function stopPolling() {
    tricklerShown = false;
}

// features: 23 N5
async function startCharge() {
    const target = Number($("target").value);
    if (!(target > 0)) {
        say("Give a target first.");
        return;
    }
    // The target as shown is the load's, stored, before the cup is asked: the charge throws the load as it is kept
    if (!await storeTarget()) {
        return;
    }
    if (!await askCup()) {
        return;
    }
    const body = $("load").options.length > 0 ? {charge_profile: Number($("load").value)} : {};
    const reply = await api("POST", "/api/v1/charge/start", body);
    reply.ok ? say("") : refusal(reply, "Not started");
    poll();
}

async function stopCharge() {
    const reply = await api("POST", "/api/v1/charge/stop", {});
    reply.ok ? say("") : refusal(reply, "Not stopped");
    poll();
}

// The load, its powder and its target, each written into the chosen load and stored at once (ADR-014), as the screen
// stores them at its confirm: the page leaves nothing changed and not stored. False when refused, said: not changed,
// or changed and not stored when the write went and the store was refused
async function writeCharge(values, what) {
    let reply = await api("PATCH", "/api/v1/charge", values);
    if (!reply.ok) {
        refusal(reply, `${what} not changed`);
        return false;
    }
    reply = await api("POST", "/api/v1/charge_profiles/save", {});
    reply.ok ? say("") : refusal(reply, `${what} changed, not stored`);
    return reply.ok;
}

async function chooseLoad() {
    await writeCharge({charge_profile: Number($("load").value)}, "Load");
    poll();
}

async function choosePowder() {
    await writeCharge({powder_profile: Number($("powder").value)}, "Powder");
    poll();
}

// The target: stored when it is typed and left, or a moment after the last of its keys (targetTimer), so a run of
// presses is one store and not one each
async function storeTarget() {
    clearTimeout(targetTimer);
    targetTimer = null;
    const target = Number($("target").value);
    const kept = charge !== null && charge.target !== null && Number(charge.target).toFixed(decimals) === target.toFixed(decimals);
    if (!(target > 0) || kept) {
        renderCharge();     // nothing to store: an emptied field shows the load's target again
        return target > 0;
    }
    const stored = await writeCharge({target}, "Target");
    poll();
    return stored;
}

function stepTarget(direction) {
    const step = Math.pow(10, -decimals) * 10;
    const value = Math.max(Number($("target").value || 0) + direction * step, step);
    $("target").value = value.toFixed(decimals);
    clearTimeout(targetTimer);
    targetTimer = setTimeout(storeTarget, TARGET_SETTLE_MS);
}

async function sendPurgeSpeed() {
    const reply = await api("PATCH", "/api/v1/purge", {speed_rps: purgeSpeed, time_s: 5});
    if (!reply.ok) {
        refusal(reply, "Speed not set");
        purgeSpeed = 0;
    }
    renderPurge();
}

async function startPurge() {
    if (!await askCup()) {
        return;
    }
    const reply = await api("POST", "/api/v1/purge/start", {});
    if (!reply.ok) {
        refusal(reply, "Purge not started");
        return;
    }
    say("");
    purgeSpeed = 0;
    keepPurge();
    poll();
}

// The speed sent again while the purge runs, each time with its 5 s: for a purge begun here or elsewhere alike
function keepPurge() {
    if (purgeTimer === null) {
        purgeTimer = setInterval(() => purgeSpeed !== 0 && sendPurgeSpeed(), PURGE_RESEND_MS);
    }
}

function stepPurge(direction) {
    purgeSpeed = Math.max(-PURGE_MAX, Math.min(PURGE_MAX, purgeSpeed + direction * PURGE_STEP));
    keepPurge();
    sendPurgeSpeed();
}

async function stopPurge() {
    const reply = await api("POST", "/api/v1/purge/stop", {});
    reply.ok ? say("") : refusal(reply, "Purge not stopped");
    poll();
}

async function zero() {
    const reply = await api("POST", "/api/v1/scale/zero", {});
    reply.ok ? say("Zeroed.", "good") : refusal(reply, "Not zeroed");
}

// The page: its controls wired once, its polling only while it is shown
let tricklerWired = false;

PAGES.trickler = {
    async enter() {
        if (!tricklerWired) {
            tricklerWired = true;
            $("start").onclick = startCharge;
            $("stop").onclick = stopCharge;
            $("load").onchange = chooseLoad;
            $("powder").onchange = choosePowder;
            $("target").onchange = storeTarget;
            $("zero").onclick = zero;
            $("purge-start").onclick = startPurge;
            $("purge-stop").onclick = stopPurge;
            $("seg-charge").onclick = () => show("charge");
            $("seg-purge").onclick = () => show("purge");
            document.querySelectorAll("[data-step]").forEach((b) => b.onclick = () => stepTarget(Number(b.dataset.step)));
            document.querySelectorAll("[data-speed]").forEach((b) => b.onclick = () => stepPurge(Number(b.dataset.speed)));
        }
        // The loads' and the powders' names and the charge's decimals again at each visit: each may have changed elsewhere
        listsRead = false;
        const [settings] = await Promise.all([api("GET", "/api/v1/settings/charge"), readLists()]);
        if (settings.ok && settings.data.decimal_places) {
            decimals = settings.data.decimal_places;
        }
        startPolling();
    },
    leave() {
        // A target stepped and not yet stored is stored as the page goes
        if (targetTimer !== null) {
            storeTarget();
        }
        stopPolling();
    },
};
