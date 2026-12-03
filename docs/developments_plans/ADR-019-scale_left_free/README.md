# ADR-019: the G&G's zero made reliable, and the scale left free when nothing needs it

Status: **Open**: approved by the owner 2026-12-03 ("Yes you shall start working on the ADR-019"), started while ADR-018 is open at its gate 3, at the owner's word; gate 1 under way ([progress](progress.md)). Written 2026-12-03 from [issue #153](https://github.com/eamars/OpenTrickler-RP2040-Controller/issues/153) (a user's G&G JJ100B), which the owner took up ("That's a good idea. I will pick this one", 2026-12-01), and rewritten the same day on the owner's account of the cause (below), which the issue does not describe. Read in the code at `9b74d079` (main).

## What we want

- **A zero sent to a G&G lands, every time.** The README lists the G&G's "Zero from the unit" as "✔️ (unreliable)". A strain-gauge scale's zero creeps. A throw then waits for a zero that never comes, and a zero sent from the unit may be lost.
- **A zero from the web while a throw waits for zero,** as the screen and the API already take one. Today the web's Zero is greyed out the whole time a charge runs.
- **The scale left alone while nothing needs a weight,** so its own keys work: its tare, its calibration, its unit. Today the G&G is asked four times a second from the start to power-off, and the issue reports that its keys then do nothing. The only way to calibrate it is to switch the unit off.

## Owner's direction

- 2026-12-03, the cause: "There is a controller design failure in most G&G scales, where if we are keep transmitting !p, or whatever the poll command used to get the scale measurement, will clog up the G&G controller. Causing some command discarded, from both front screen and serial, zero included." And the way: "stop spamming the G&G scale first, perhaps wait for the measurement to stop, then send the zero command, then re-enable the poll. This SHOULD ideally resolve the G&G zero issue". The "unstable" mark is the README's "(unreliable)", in the supported scales' table.
- 2026-12-01, on the issue: "That's a good idea. I will pick this one and take a look today. This change will only be charged into v2.x branch."
- ADR-010: the scale's calibration from the unit was removed: "The calibration should be removed as no scale supports that".
- ADR-002: auto tare (PR #46, issue #45) was dropped.
- 2026-12-03, the bench's scale: "I'm using G&G JJ223BF, for which isn't idential to the JJ100B the most people uses. so any measurement from my units are for reference only. If possible I don't want to hard code measurement from my unit in the production code. Some margin should always be expected."
- AGENTS.md, "No unit": a weight is a number alone.

## Why here

After ADR-018, which is open: one ADR at a time. This ADR touches the scale's reader and the web page, and not the charge's control.

## What we know

- **Who is asked.** Of the makes, only the G&G (`gng_scale.c`) has a `request`: `!p` every `request_ms` = 250 ms, sent by the scale's one reader (`scale_reader.c`) whatever the unit is doing. Every other make streams by itself. v1.21 asked the same way, every 250 ms.
- **How a zero goes out today.** `scale_ask_zero()` (`scale.c`) is called by whoever asks: the screen, the API or the calibration. It counts the zero, then writes the make's zero (`!t`) at once from that task. `scale_write` holds a mutex, so the bytes of `!t` and `!p` never mix. Nothing, though, keeps `!t` from going out just after a `!p`, while the scale is still answering it. On the owner's account, that is when the scale's controller discards a command.
- **The zero's count guards the charge.** A charge waiting for zero takes no reading from before a zero, and goes into its pour only with no zero asked since (`charge_mode_wait_for_zero`, under the lock the API's zero takes). The count moves at the ask, so a zero asked holds the pour off from that moment.
- **The G&G's commands** (`gng_scale.c`, and v1.21's): p a reading, q calibrate, s the unit, t tare, u the backlight. v1.21 had `!q` written (`scalegng_press_cal_key`) and never called it. Only tare (`!t`) is used today, as the make's zero.
- **What reads a weight when no job runs:** the screen's pages that show one (`menu_nav.c`, `scale_get_current_measurement()`), the web's live weight (`GET /api/v1/scale` and the event stream, which follows the weight), and the console's `state`.
- **A weight is never stale today.** `scale_get_current_measurement()` gives the last reading, however old. A scale that stops sending leaves its last weight shown (only before the first reading is it NaN). The scale's rhythm (ADR-013, `scale_publish_measurement`) keeps the time between readings, so a long quiet would be counted as one interval. It is a median of 16, so one gap does not move it.
- **The zero, while a throw waits for zero** (`zeroing`):
  - the screen offers Zero there (`menu_nav.c`, `JOB_ACTION_ZERO`);
  - the API takes `POST /api/v1/scale/zero` there to put right a drift, within 5 times `zero_mean_margin` of zero, and refuses beyond that with `409 weight_off_zero` and the weight (api_v1.md, "A zero over the API"; review S3);
  - the web page disables its Zero whenever a charge runs (`trickler.js`: `$("zero").disabled = running`). Its comment says "the charge zeroes the pan itself", but the charge sends no zero: it waits for the scale to read zero, steady.
- **The bench:** the Pico W's controller has a G&G JJ223BF on its port, but it was not read at ADR-007's close: "its jumper in doubt" (HANDOVER). The JJ223BF and the issue's JJ100B are both of the JJB series, with one protocol (`manuals/configure_g&g_scales.md`), but they are not the same scale, and most users have the JJ100B. What the JJ223BF shows is a reference, not the figure the firmware is built to (the owner).

## What we do

**Gate 1: the reader owns the line, and the zero is sent in a quiet.** First reproduced on the bench's G&G, a weight on the pan, 50 zeros each way, counting the zeros the scale did not take:
1. today's code, the poll running;
2. the poll stopped by hand.

If the second loses none and the first does, the owner's account holds, and the gate is built: every command to a scale that is asked goes through its reader, which:
- stops asking;
- waits for the reply to the last `!p` to end, at most two poll intervals;
- leaves a quiet gap, then sends `!t`;
- holds the poll while the scale tares, then asks again.

**No figure of the bench's scale is built in** (the owner). Each wait follows what the scale shows on the line where it can: the last reply is waited for by its frame's end, not by a time. Where only a time will do (the quiet gap, the hold while the scale tares), it is set from what the scale's own rhythm says or with a wide margin over what the JJ223BF needs, and the code says which. The JJ223BF's figures go into the progress as a reference. The zero is still counted at the ask, so a charge's pour is held off from that moment as today. The reply in flight when the zero was asked is dropped, so a charge takes no reading from before the tare lands. A make that streams sends its zero at once, as today. If zeros are still lost with the gap, no retry is added on top: the account is looked at again first.

**Gate 2: the web's Zero while a throw waits for zero.** The page's Zero is enabled in `zeroing`, as on the screen. It is disabled while a throw pours and while the unit waits for the cup, where a zero would start a throw on a bare pan. The API's rule and its refusal stay as they are, and the page shows the refusal's words (a creep past the band: "zero at the unit"). The web only. Nothing in the firmware's C changes. After gate 1, because on a G&G it is one more zero to lose until then.

**Gate 3: the scale asked only while a weight is wanted.** First looked at on the bench's G&G, as a reference: which of its keys answer at today's 250 ms, and which with no asks at all; and how long its first reading takes after a quiet. The way chosen depends on none of these figures. Then, by one of these ways (the owner's word):
- **a. Wanted by a reader** (recommended). The scale is asked while a job runs (a charge, a purge, a calibration) and for 5 s after anything reads a weight (the screen's page, the web's live weight, the API, the console). Otherwise it is not asked. A weight not asked for longer than that reads as none: `null` in the API and "?" on the screen, as a scale that is not known reads. A quiet is not counted in the scale's rhythm. The scale is free whenever nobody watches its weight. Cost: a web page left open on the live weight keeps the scale asked. The page says so beside the weight ("the scale is read while this page is open").
- **b. Only during a job:** the reporter's third option. It is simpler, but with a G&G no weight shows on the web or the screen until a charge starts.
- **c. A person lets the scale go:** a row "Free the scale" for a time. A feature to find and remember, and no weight meanwhile.

The asking rate stays 250 ms while the scale is asked. During a charge the scale's own keys stay as clogged as today: its zero comes from the unit then, by gates 1 and 2.

## How the unit shows it works

All on the Pico W with the G&G read, its jumper settled first. This is application-layer work, so one unit is enough (AGENTS.md).
- **Gate 1:** the 50 zeros with the gate built, none lost; and 50 more with the gap and the hold cut to half, none lost either, so the margin is at least twice what this scale needs. A charge on the G&G zeroed from the screen while it waits for zero, then thrown for real by the owner. The README's "(unreliable)" removed in the same branch. On the simulated scale and the A&D: `charge_cycle` passes, and the A&D's zero and frames are as today's (`scale_frames`).
- **Gate 2:** on the stand-in (`tests/web_test.py`), the page's Zero enabled in `zeroing` and disabled while pouring and waiting for the cup. On the unit, a drift put right from the web while a throw waits for zero, and the throw starts. A drift past the band is refused, with the page showing the refusal.
- **Gate 3:** at the idle main menu, the scale's own tare, calibration and unit keys work (the owner's hands). The web's live weight shows within a second of opening the page. A charge on the G&G reads as today (`scale_frames`). `menu_tour --compare` and `api_check` pass.

## To settle with the owner

1. Gate 3's way: **a** is recommended.
2. ~~Whether the issue's reporter is asked to try gate 1's image on a JJ100B~~: no (the owner, 2026-12-03: "No need to post").
3. The issue's first option, calibration sent from the unit (`!q`): it is not proposed here. ADR-010 removed the scale's calibration ("no scale supports that"), but the G&G does list a calibrate command. With gate 3 the scale's own CAL key works whenever nothing reads the weight, and that is the reporter's preferred way.

## Not in this ADR

- An automatic tare when the zero creeps: auto tare was dropped by ADR-002.
- A zero over the API past its band: the API's rule (review S3) stands. Past it, a person zeroes at the unit.
- A slower poll during a charge: the charge's period is not tied to the scale's (ADR-018), but a slower G&G would read a throw later.
