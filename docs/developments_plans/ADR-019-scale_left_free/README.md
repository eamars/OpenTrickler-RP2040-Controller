# ADR-019: a scale left free when nothing needs it, and its zero from the web

Status: **Draft**, for the owner's approval. Written 2026-12-03 from [issue #153](https://github.com/eamars/OpenTrickler-RP2040-Controller/issues/153) (a user's G&G JJ100B), which the owner took up ("That's a good idea. I will pick this one", 2026-12-01). Read in the code at `d208cf02` (main).

## What we want

- **A scale the unit asks for each reading is left alone while nothing needs a weight,** so its own keys work: its tare, its calibration, its unit. Today the G&G is asked four times a second from the start to power-off. The issue reports that its keys then do nothing. The only way to calibrate it is to switch the unit off.
- **A zero from the web while a throw waits for zero,** as the screen and the API already take one. A strain-gauge scale's zero creeps. A throw then waits for a zero that never comes, and the web's Zero is greyed out the whole time a charge runs.

## Owner's direction

- 2026-12-01, on the issue: "That's a good idea. I will pick this one and take a look today. This change will only be charged into v2.x branch."
- ADR-010: the scale's calibration from the unit was removed: "The calibration should be removed as no scale supports that".
- ADR-002: auto tare (PR #46, issue #45) was dropped.
- AGENTS.md, "No unit": a weight is a number alone.

## Why here

After ADR-018, which is open: one ADR at a time. This ADR touches the scale's reader and the web page, and not the charge's control.

## What we know

- **Who is asked.** Of the makes, only the G&G (`gng_scale.c`) has a `request`: `!p` every `request_ms` = 250 ms, sent by the scale's one reader (`scale_reader.c`) whatever the unit is doing. Every other make streams by itself and is not touched here. v1.21 asked the same way, every 250 ms.
- **The G&G's commands** (`gng_scale.c`, and v1.21's): p a reading, q calibrate, s the unit, t tare, u the backlight. v1.21 had `!q` written (`scalegng_press_cal_key`) and never called it. Only tare (`!t`) is used today, as the make's zero.
- **What reads a weight when no job runs:** the screen's pages that show one (`menu_nav.c`, `scale_get_current_measurement()`), the web's live weight (`GET /api/v1/scale` and the event stream, which follows the weight), and the console's `state`.
- **A weight is never stale today.** `scale_get_current_measurement()` gives the last reading, however old. A scale that stops sending leaves its last weight shown (only before the first reading is it NaN). The scale's rhythm (ADR-013, `scale_publish_measurement`) keeps the time between readings, so a long quiet would be counted as one interval. It is a median of 16, so one gap does not move it.
- **The zero, while a throw waits for zero** (`zeroing`):
  - the screen offers Zero there (`menu_nav.c`, `JOB_ACTION_ZERO`), under the lock the charge pours under;
  - the API takes `POST /api/v1/scale/zero` there to put right a drift, within 5 times `zero_mean_margin` of zero, and refuses beyond that with `409 weight_off_zero` and the weight (api_v1.md, "A zero over the API"; review S3);
  - the web page disables its Zero whenever a charge runs (`trickler.js`: `$("zero").disabled = running`). Its comment says "the charge zeroes the pan itself", but the charge sends no zero: it waits for the scale to read zero, steady (`charge_mode_wait_for_zero`).
- **The bench:** the Pico W's controller has a G&G JJ223BF on its port, but it was not read at ADR-007's close: "its jumper in doubt" (HANDOVER). The JJ223BF and the issue's JJ100B are both of the JJB series, with one protocol (`manuals/configure_g&g_scales.md`).

## What we do

**Gate 1: the web's Zero while a throw waits for zero.** The page's Zero is enabled in `zeroing`, as on the screen, and disabled while a throw pours and while the unit waits for the cup (where a zero would start a throw on a bare pan). The API's rule and its refusal stay as they are, and the page shows the refusal's words (a creep past the band: "zero at the unit"). The web only. Nothing in the firmware's C changes.

**Gate 2: the scale asked only while a weight is wanted.** First measured on the bench's G&G: which of its keys answer at today's 250 ms, and which with no asks at all; and how long its first reading takes after a quiet. Then, by one of these ways (the owner's word):
- **a. Wanted by a reader** (recommended). The scale is asked while a job runs (a charge, a purge, a calibration) and for 5 s after anything reads a weight (the screen's page, the web's live weight, the API, the console). Otherwise it is not asked. A weight not asked for longer than that reads as none: `null` in the API and "?" on the screen, as a scale that is not known reads. A quiet is not counted in the scale's rhythm. The scale is free whenever nobody watches its weight. Cost: a web page left open on the live weight keeps the scale asked. The page says so beside the weight ("the scale is read while this page is open").
- **b. Only during a job:** the reporter's third option. It is simpler, but with a G&G no weight shows on the web or the screen until a charge starts.
- **c. A person lets the scale go:** a row "Free the scale" for a time. A feature to find and remember, and no weight meanwhile.

The asking rate stays 250 ms while the scale is asked. With a stream (every make but the G&G), nothing changes.

## How the unit shows it works

- Gate 1: on the stand-in (`tests/web_test.py`), the page's Zero enabled in `zeroing` and disabled while pouring and waiting for the cup. On a unit with the simulated scale, a drift past `zero_mean_margin` made while a throw waits for zero, put right from the web, and the throw starts. A drift past the band is refused, with the page showing the refusal.
- Gate 2, on the Pico W with the G&G read (its jumper settled first): at the idle main menu the scale's own tare, calibration and unit keys work (the owner's hands). The web's live weight shows within a second of opening the page. A charge on the G&G behaves as before: every reading and its rhythm are as today's (`scale_frames`), and the owner throws a charge for real. On the simulated scale and the A&D: `charge_cycle`, `menu_tour --compare` and `api_check` pass, and the A&D's frames are unchanged. This is application-layer work, so one unit is enough (AGENTS.md).

## To settle with the owner

1. Gate 2's way: **a** is recommended.
2. The issue's first option, calibration sent from the unit (`!q`): it is not proposed here. ADR-010 removed the scale's calibration ("no scale supports that"), but the G&G does list a calibrate command. With gate 2 the scale's own CAL key works whenever nothing reads the weight, and that is the reporter's preferred way.

## Not in this ADR

- An automatic tare when the zero creeps: auto tare was dropped by ADR-002.
- A zero over the API past its band: the API's rule (review S3) stands. Past it, a person zeroes at the unit.
- Other makes' asking: none of them is asked.
