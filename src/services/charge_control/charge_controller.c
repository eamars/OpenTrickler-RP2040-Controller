/*
 * ADR-009 step 2: the charge controller (charge_controller.h), ported from tools/charge_sim/step2.py's Step2 and
 * legacy_pid.py's LegacyPid, which it is judged against call for call (tests/step2_sim.py).
 */
#include "charge_controller.h"

#include <math.h>
#include <string.h>

#define PARCEL_S 0.01
#define KNOWN_TURNS 0.15        // fine turns shown since the quiet before the throw's own weight a turn is taken
#define KNOWN_ROWS 5
#define REST_TURNS 0.2          // fine turns turned out after the quiet for a throw's own, at rest, to be carried
#define FIT_ROUNDS 4            // the weight a turn and its lags solved together
#define BACKOFF_MOST_MS 15000.0


// Step 1's lag at a flow: straight between the table's points, the end's value beyond them (numpy.interp)
static double lag_at(const charge_config_t *config, double flow) {
    const int n = config->lag_count;
    if (flow <= config->lag_flow_per_s[0]) {
        return config->lag_s[0];
    }
    for (int i = 1; i < n; i++) {
        if (flow < config->lag_flow_per_s[i]) {
            double slope = ((double) config->lag_s[i] - config->lag_s[i - 1]) /
                           ((double) config->lag_flow_per_s[i] - config->lag_flow_per_s[i - 1]);
            return slope * (flow - config->lag_flow_per_s[i - 1]) + config->lag_s[i - 1];
        }
    }
    return config->lag_s[n - 1];
}


static double lag_most(const charge_config_t *config) {
    double most = config->lag_s[0];
    for (int i = 1; i < config->lag_count; i++) {
        most = fmax(most, config->lag_s[i]);
    }
    return most;
}


// The middle of a few values, the two middle ones' mean for an even count (statistics.median, numpy.median)
static double median_of(const double *values, int count) {
    double sorted[CHARGE_LAG_POINTS > CHARGE_CARRY_THROWS ? CHARGE_LAG_POINTS : CHARGE_CARRY_THROWS];
    for (int i = 0; i < count; i++) {
        int j = i;
        while (j > 0 && sorted[j - 1] > values[i]) {
            sorted[j] = sorted[j - 1];
            j--;
        }
        sorted[j] = values[i];
    }
    return count % 2 ? sorted[count / 2] : (sorted[count / 2 - 1] + sorted[count / 2]) / 2.0;
}


static double lag_median(const charge_config_t *config) {
    double lags[CHARGE_LAG_POINTS];
    for (int i = 0; i < config->lag_count; i++) {
        lags[i] = config->lag_s[i];
    }
    return median_of(lags, config->lag_count);
}


bool charge_controller_carried(const charge_controller_t *controller, double *k) {
    if (controller->carry_count == 0) {
        if (controller->config.fine_weight_per_turn > 0.0f) {
            *k = controller->config.fine_weight_per_turn;
            return true;
        }
        return false;
    }
    *k = median_of(controller->carry, controller->carry_count);
    return true;
}


void charge_controller_init(charge_controller_t *controller) {
    controller->carry_count = 0;
    controller->done = true;
    controller->coarse_rps = 0.0;
    controller->fine_rps = 0.0;
    controller->fit_late = 0;
}


static const charge_parcel_t *parcel_at(const charge_controller_t *controller, int i) {
    return &controller->room->parcels[controller->parcel_first + i];
}


static double parcel_at_s(const charge_controller_t *controller, const charge_parcel_t *parcel) {
    return (controller->start_ms + parcel->at_ms) / 1000.0;
}


static double parcel_speed(const charge_parcel_t *parcel) {
    return parcel->turns / (parcel->ms / 1000.0);
}


static void room_cut(charge_controller_t *controller);


// A parcel kept. Before the quiet only those the air may need again; from the quiet on every one, for the throw's own
// weight a turn and its rest; past the room the oldest go, and the throw is cut
static void parcel_keep(charge_controller_t *controller, double at_s, double turns, double now_s) {
    if (!controller->quiet_known) {
        double newest = lag_most(&controller->config) + PARCEL_S;
        while (controller->parcel_count > 0 &&
               parcel_at_s(controller, parcel_at(controller, 0)) < now_s - newest) {
            controller->parcel_first++;
            controller->parcel_count--;
        }
    }
    if (controller->parcel_first + controller->parcel_count == CHARGE_PARCELS_MAX) {
        if (controller->parcel_count == CHARGE_PARCELS_MAX) {
            controller->parcel_first++;
            controller->parcel_count--;
            room_cut(controller);
        }
        memmove(controller->room->parcels, &controller->room->parcels[controller->parcel_first],
                (size_t) controller->parcel_count * sizeof(charge_parcel_t));
        controller->parcel_first = 0;
    }
    charge_parcel_t *parcel = &controller->room->parcels[controller->parcel_first + controller->parcel_count];
    parcel->turns = (float) turns;
    parcel->at_ms = (uint32_t) lround(at_s * 1000.0 - controller->start_ms);
    parcel->ms = (uint32_t) lround((now_s - at_s) * 1000.0);
    controller->parcel_count++;
    controller->turned_total += turns;
    if (controller->parcel_count > controller->parcels_most) {
        controller->parcels_most = controller->parcel_count;
    }
    if (controller->rest_known) {
        controller->rest_certain += turns;      // turned out after the quiet: not shown at it
    }
}


static void air_add(charge_controller_t *controller, double due_s, double turns) {
    if (controller->air_count == CHARGE_AIR_MAX) {
        return;                         // never on the lags a scale has: the oldest parcels show first
    }
    charge_air_t *air = &controller->room->air[(controller->air_first + controller->air_count) % CHARGE_AIR_MAX];
    air->due_s = due_s;
    air->turns = (float) turns;
    controller->air_count++;
    controller->unseen += turns;
}


bool charge_controller_start(charge_controller_t *controller, charge_room_t *room, double target, double now_ms) {
    const charge_config_t *config = &controller->config;
    if ((room == NULL && config->forecast) || config->lag_count < 1 || config->lag_count > CHARGE_LAG_POINTS) {
        return false;
    }
    controller->room = room;
    controller->start_ms = now_ms;
    controller->target = target;
    // The target less the fine threshold in whole thousandths, and half of one: a reading exactly there ends the throw
    // at every target, where a float's rounding decided it (ADR-026)
    controller->stop_at = (round(target * 1000.0) - round((double) config->fine_threshold * 1000.0) - 0.5) / 1000.0;
    controller->coarse_target = fmax(0.0, target - config->coarse_threshold);
    controller->coarse_rps = 0.0;
    controller->fine_rps = 0.0;
    controller->done = false;
    controller->coarse_integral = 0.0;
    controller->fine_integral = 0.0;
    controller->coarse_last_error = 0.0;
    controller->fine_last_known = false;
    controller->last_sample_ms = now_ms;
    controller->first_sample = true;
    controller->coarse_moves = true;
    controller->backoff_on = false;
    controller->fine_speed = 0.0;
    controller->parcel = 0.0;
    controller->parcel_start_s = now_ms / 1000.0;
    controller->last_tick_s = now_ms / 1000.0;
    controller->reading = 0.0;
    controller->quiet_known = false;
    controller->k_known = charge_controller_carried(controller, &controller->k);
    controller->air_k = controller->k_known ? controller->k : 0.0;
    controller->own_known = false;
    controller->held = false;
    controller->fit_cut = false;
    controller->rest_known = false;
    controller->rest_cut = false;
    controller->edge_count = 0;
    controller->unseen = 0.0;
    controller->air_first = 0;
    controller->air_count = 0;
    controller->parcel_first = 0;
    controller->parcel_count = 0;
    controller->parcels_most = 0;
    controller->row_count = 0;
    controller->turned_total = 0.0;
    controller->starve_known = false;
    controller->starved = false;
    controller->fit_next_ms = now_ms + CHARGE_FIT_LEAST_MS;
    controller->fit_running = false;
    controller->fit_done = false;
    return true;
}


static double forecast(const charge_controller_t *controller) {
    if (!controller->config.forecast) {
        return controller->reading;
    }
    return controller->reading + (controller->k_known ? controller->k * controller->unseen : 0.0);
}


// The throw's end, main's rule: the reading the fine threshold under the target or nearer (charge_mode.c's loop before
// ADR-009). The PID still aims at the target itself
static bool reached(const charge_controller_t *controller) {
    return controller->reading >= controller->stop_at;
}


static void stop(charge_controller_t *controller) {
    controller->fine_rps = 0.0;
    controller->coarse_rps = 0.0;
    controller->done = true;
}


static void fit_boundary(charge_controller_t *controller);
static void fit_work(charge_controller_t *controller, int budget);


void charge_controller_tick(charge_controller_t *controller, double now_ms) {
    const charge_config_t *config = &controller->config;
    if (controller->done) {
        return;
    }
    double now = now_ms / 1000.0;
    double dt = now - controller->last_tick_s;
    controller->last_tick_s = now;
    double change = config->acceleration_rps2 * dt;
    double v = controller->fine_speed;
    v = v < controller->fine_rps ? fmin(controller->fine_rps, v + change) : fmax(controller->fine_rps, v - change);
    controller->fine_speed = v;
    // The fine tube's turns in parcels, the air and the quiet: only in a room lent (none: nothing kept, nothing learned)
    if (controller->room != NULL) {
        if (v > 0.0) {
            controller->parcel += v * dt;
        }
        if (now - controller->parcel_start_s >= PARCEL_S) {
            if (controller->parcel > 0.0) {
                double speed = controller->parcel / (now - controller->parcel_start_s);
                parcel_keep(controller, controller->parcel_start_s, controller->parcel, now);
                air_add(controller, controller->parcel_start_s +
                                    lag_at(config, speed * (controller->k_known ? controller->k : 0.0)),
                        controller->parcel);
            }
            controller->parcel = 0.0;
            controller->parcel_start_s = now;
        }
        while (controller->air_count > 0 && controller->room->air[controller->air_first].due_s <= now) {
            controller->unseen -= controller->room->air[controller->air_first].turns;
            controller->air_first = (controller->air_first + 1) % CHARGE_AIR_MAX;
            controller->air_count--;
        }
        if (!controller->quiet_known && !controller->coarse_moves && !controller->backoff_on) {
            controller->quiet_known = true;
            controller->quiet_at_s = now + lag_most(config) + config->settle_s;
        }
        // The throw's own weight a turn, on the controller's own clock: published and begun again at each boundary,
        // the next a tenth of the time since the first reading kept away (its work grows with it), at least
        // CHARGE_FIT_LEAST_MS; worked out on the ticks between, each tick its share of what is left until the boundary
        if (now_ms >= controller->fit_next_ms) {
            fit_boundary(controller);
            double since_rows = controller->row_count > 0 ? now_ms - controller->rows_ms : 0.0;
            controller->fit_next_ms = now_ms + fmax(CHARGE_FIT_LEAST_MS, CHARGE_FIT_SHARE * since_rows);
        } else if (controller->fit_running) {
            int left = (FIT_ROUNDS - controller->fit_round) *
                       (controller->fit_parcels - controller->fit_first + 2 * controller->fit_rows);
            int ticks = (int) (controller->fit_next_ms - now_ms);
            fit_work(controller, ticks > 1 ? (left + ticks - 1) / ticks : left);
        }
    }
    // The stop, once the reading is within the fine threshold under the target (main's rule): never cut on the forecast
    if (controller->fine_rps > 0.0 && reached(controller)) {
        stop(controller);
    }
}


static void fit_end(charge_controller_t *controller, bool ok) {
    controller->fit_running = false;
    controller->fit_done = true;
    controller->fit_ok = ok;
}


// A round's start: no turns shown at any reading yet, its parcels from the first that can show
static void fit_round_begin(charge_controller_t *controller) {
    for (int r = 0; r < controller->fit_rows; r++) {
        controller->room->shown_at_row[r] = 0.0;
    }
    controller->fit_stage = 0;
    controller->fit_i = controller->fit_first;
    controller->fit_lo = 0;
}


/*
 * The throw's own weight a turn: the slope of the readings since the quiet on the fine turns shown, each parcel shown
 * after the lag at its own flow, and so at the weight a turn being found: solved by repeating from the table's middle
 * lag. None until KNOWN_TURNS are shown in KNOWN_ROWS readings. Each parcel's turns count from the first reading at
 * or after it is due (numpy's searchsorted on the parcels sorted by when they are due, done the other way round).
 * Taken over the parcels and readings kept at its boundary (they are only added to after it, never moved but by the
 * room's cut, which ends the fit), and worked out a slice at a time: at most `budget` parcels placed or readings
 * summed, all of it for a budget below 0. Each parcel's reading is walked to from the last one's: the same reading a
 * binary search finds, the readings being in time's order
 */
static void fit_work(charge_controller_t *controller, int budget) {
    const charge_config_t *config = &controller->config;
    const double start_s = controller->start_ms / 1000.0;
    const charge_row_t *rows = controller->room->rows;
    double *shown = controller->room->shown_at_row;
    const int n = controller->fit_rows;
    while (controller->fit_running && budget != 0) {
        if (controller->fit_stage == 0) {
            // Each parcel's turns at the reading it is first shown at
            const double middle = lag_median(config);
            while (controller->fit_i < controller->fit_parcels && budget != 0) {
                const charge_parcel_t *parcel = parcel_at(controller, controller->fit_i);
                double lag = controller->fit_round == 0 ? middle :
                             lag_at(config, parcel_speed(parcel) * controller->fit_k);
                double due = parcel_at_s(controller, parcel) + lag;
                // the first reading at or after it is due; none: never shown
                int lo = controller->fit_lo;
                while (lo < n && (start_s + rows[lo].t_s) < due) {
                    lo++;
                }
                while (lo > 0 && (start_s + rows[lo - 1].t_s) >= due) {
                    lo--;
                }
                controller->fit_lo = lo;
                if (lo > 0 && lo < n) {
                    shown[lo] += parcel->turns;
                }
                controller->fit_i++;
                budget--;
            }
            if (controller->fit_i == controller->fit_parcels) {
                controller->fit_stage = 1;
                controller->fit_i = 0;
                controller->fit_x = 0.0;
                controller->fit_sum_x = 0.0;
                controller->fit_sum_w = 0.0;
            }
        } else if (controller->fit_stage == 1) {
            // x: the turns shown since the first reading
            while (controller->fit_i < n && budget != 0) {
                controller->fit_x += shown[controller->fit_i];
                shown[controller->fit_i] = controller->fit_x;
                controller->fit_sum_x += controller->fit_x;
                controller->fit_sum_w += rows[controller->fit_i].weight;
                controller->fit_i++;
                budget--;
            }
            if (controller->fit_i == n) {
                if (controller->fit_x < KNOWN_TURNS) {
                    fit_end(controller, false);
                    return;
                }
                controller->fit_stage = 2;
                controller->fit_i = 0;
                controller->fit_sxx = 0.0;
                controller->fit_sxw = 0.0;
            }
        } else {
            // The least squares' slope of the weights on x
            const double mean_x = controller->fit_sum_x / n;
            const double mean_w = controller->fit_sum_w / n;
            while (controller->fit_i < n && budget != 0) {
                double dx = shown[controller->fit_i] - mean_x;
                controller->fit_sxx += dx * dx;
                controller->fit_sxw += dx * (rows[controller->fit_i].weight - mean_w);
                controller->fit_i++;
                budget--;
            }
            if (controller->fit_i == n) {
                double k = controller->fit_sxw / controller->fit_sxx;
                if (!(k > 0.0)) {
                    fit_end(controller, false);
                    return;
                }
                controller->fit_k = k;
                controller->fit_round++;
                if (controller->fit_round == FIT_ROUNDS) {
                    fit_end(controller, true);
                    return;
                }
                fit_round_begin(controller);
            }
        }
    }
}


/*
 * A boundary of the controller's clock: the fit begun at the one before published (finished here if the ticks did
 * not), and another begun on what is kept now. The throw's own is found only where it is taken: with nothing carried,
 * and while the room holds the throw; past it the own is held as last found
 */
static void fit_boundary(charge_controller_t *controller) {
    if (controller->fit_running) {
        fit_work(controller, -1);
        controller->fit_late++;
    }
    if (controller->fit_done) {
        controller->own_known = controller->fit_ok;
        if (controller->fit_ok) {
            controller->own = controller->fit_k;
        }
        controller->fit_done = false;
    }
    double carried;
    if (charge_controller_carried(controller, &carried) || controller->fit_cut) {
        return;
    }
    controller->fit_parcels = controller->parcel_count;
    controller->fit_rows = controller->row_count;
    controller->fit_round = 0;
    controller->fit_k = 0.0;
    if (controller->fit_rows < KNOWN_ROWS) {
        fit_end(controller, false);
        return;
    }
    // A parcel due before the first reading kept, at the slowest lag, is shown at no reading the fit counts: the
    // parcels from the first that can be (they are in the order turned out). The same answers as taking them all; a
    // millisecond's room for the lag's interpolation rounding
    const double first_row = controller->start_ms / 1000.0 + controller->room->rows[0].t_s;
    const double slowest = lag_most(&controller->config) + 0.001;
    int lo = 0, hi = controller->fit_parcels;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (parcel_at_s(controller, parcel_at(controller, mid)) + slowest < first_row) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    controller->fit_first = lo;
    fit_round_begin(controller);
    controller->fit_running = true;
}


// The room's cut: the parcels kept are moved, so a fit under way ends; the own is held as last found
static void room_cut(charge_controller_t *controller) {
    controller->fit_cut = true;
    controller->fit_running = false;
    controller->fit_done = false;
}


// The weight a turn the forecast takes now: the carried one where there is one, else the throw's own as last
// published. When it changed, the air's parcels are made due again at it: those turned out within the slowest lag of
// now, found from the newest back (the parcels are kept in the order turned out). Unchanged, the air is as the ticks
// made it at that weight a turn, and a reading's work does not grow with how often the scale reads
static void choose(charge_controller_t *controller) {
    const charge_config_t *config = &controller->config;
    double carried;
    bool has_carried = charge_controller_carried(controller, &carried);
    controller->k_known = has_carried || controller->own_known;
    controller->k = has_carried ? carried : controller->own;
    double now = controller->last_tick_s;
    double k = controller->k_known ? controller->k : 0.0;
    if (k == controller->air_k) {
        return;
    }
    controller->air_k = k;
    controller->air_first = 0;
    controller->air_count = 0;
    controller->unseen = 0.0;
    double newest = lag_most(config) + PARCEL_S;
    int first = controller->parcel_count;
    while (first > 0 && parcel_at_s(controller, parcel_at(controller, first - 1)) >= now - newest) {
        first--;
    }
    for (int i = first; i < controller->parcel_count; i++) {
        const charge_parcel_t *parcel = parcel_at(controller, i);
        double at = parcel_at_s(controller, parcel);
        double due = at + lag_at(config, parcel_speed(parcel) * k);
        if (due > now) {
            air_add(controller, due, parcel->turns);
        }
    }
}


/*
 * The first reading after the quiet: the parcels turned out within the slowest lag before it kept as its edge (whether
 * each is shown at it depends on the weight a turn, known only at rest), those since the quickest lag before it
 * counted as not shown at it; every parcel after counts too (parcel_keep)
 */
static void rest_begin(charge_controller_t *controller, double quiet_s, double weight) {
    const charge_config_t *config = &controller->config;
    double quickest = config->lag_s[0];
    for (int i = 1; i < config->lag_count; i++) {
        quickest = fmin(quickest, config->lag_s[i]);
    }
    controller->rest_known = true;
    controller->rest_quiet_s = quiet_s;
    controller->rest_at_quiet = weight;
    controller->rest_certain = 0.0;
    for (int i = 0; i < controller->parcel_count; i++) {
        const charge_parcel_t *parcel = parcel_at(controller, i);
        double at = parcel_at_s(controller, parcel);
        if (at > quiet_s - quickest) {
            controller->rest_certain += parcel->turns;
        } else if (at >= quiet_s - lag_most(config) - PARCEL_S) {
            if (controller->edge_count == CHARGE_EDGE_MAX) {
                controller->rest_cut = true;
                continue;
            }
            controller->room->edge[controller->edge_count++] = *parcel;
        }
    }
}


static double derivative_of(const charge_controller_t *controller, double error, double last_error,
                            double elapsed_ms) {
    if (controller->first_sample || elapsed_ms <= 0.0) {
        return 0.0;
    }
    return (error - last_error) / elapsed_ms;
}


// The coarse tube turned back for the stored turns once it stops, as coarse_trickler_backoff() does
static void backoff(charge_controller_t *controller, double now_ms) {
    const charge_config_t *config = &controller->config;
    if (!config->backoff_enable || config->backoff_turns <= 0.0f) {
        return;
    }
    double speed = config->backoff_rps > 0.0f ? config->backoff_rps : config->coarse.least_rps;
    if (speed <= 0.0) {
        return;
    }
    double time_ms = fmin(BACKOFF_MOST_MS, config->backoff_turns / speed * 1000.0);
    if (time_ms < 1.0) {
        return;
    }
    controller->coarse_rps = -speed;
    controller->backoff_on = true;
    controller->backoff_until_ms = now_ms + time_ms;
}


// After the coarse tube's stop, with a weight a turn known: CHARGE_STARVED_TURNS of the fine tube's turns shown that
// raised the reading by less than CHARGE_STARVED_SHARE of what they carry (step2.Step2.starving). Each window judged
// once
static bool starving(charge_controller_t *controller) {
    if (!controller->config.forecast || controller->coarse_moves || !controller->k_known || controller->k <= 0.0) {
        return false;
    }
    double shown = controller->turned_total - controller->unseen;
    if (!controller->starve_known) {
        controller->starve_known = true;
        controller->starve_shown = shown;
        controller->starve_reading = controller->reading;
        return false;
    }
    double turns = shown - controller->starve_shown;
    // At a steady 5 rev/s the 10 ms parcels are 0.05 turn, so the window ends on its turns exactly: a millionth's room
    // keeps the C (its parcels in floats) and the Python deciding at the same reading
    if (turns < CHARGE_STARVED_TURNS - 1e-6) {
        return false;
    }
    double rose = controller->reading - controller->starve_reading;
    controller->starve_shown = shown;
    controller->starve_reading = controller->reading;
    return rose < CHARGE_STARVED_SHARE * controller->k * turns;
}


void charge_controller_reading(charge_controller_t *controller, double now_ms, double weight) {
    const charge_config_t *config = &controller->config;
    if (controller->done) {
        return;
    }
    controller->reading = weight;
    if (controller->backoff_on && now_ms >= controller->backoff_until_ms) {
        controller->coarse_rps = 0.0;
        controller->backoff_on = false;
    }
    if (controller->room != NULL) {
        if (controller->quiet_known && now_ms / 1000.0 >= controller->quiet_at_s) {
            if (!controller->rest_known) {
                rest_begin(controller, now_ms / 1000.0, weight);
            }
            if (controller->row_count == 0) {
                controller->rows_ms = now_ms;
            }
            if (controller->row_count < CHARGE_ROWS_MAX) {
                charge_row_t *row = &controller->room->rows[controller->row_count++];
                row->t_s = (float) ((now_ms - controller->start_ms) / 1000.0);
                row->weight = (float) weight;
            } else {
                room_cut(controller);
            }
        }
        choose(controller);
    }

    // The stop first, whatever the coarse tube does (main's rule)
    if (reached(controller)) {
        stop(controller);
        return;
    }

    // The coarse tube: today's
    double coarse_error = controller->coarse_target - weight;
    if (coarse_error <= 0.0 && controller->coarse_moves) {
        controller->coarse_moves = false;
        controller->coarse_rps = 0.0;
        backoff(controller, now_ms);
    }
    double elapsed_ms = now_ms - controller->last_sample_ms;
    if (controller->coarse_moves && !controller->backoff_on) {
        controller->coarse_integral += coarse_error;
        double derivative = derivative_of(controller, coarse_error, controller->coarse_last_error, elapsed_ms);
        double speed = config->coarse.kp * coarse_error + config->coarse.ki * controller->coarse_integral +
                       config->coarse.kd * derivative;
        controller->coarse_rps = fmax(config->coarse.least_rps, fmin(speed, config->coarse.most_rps));
    }

    // A starved fine tube: its turns shown no longer raise the reading
    if (starving(controller)) {
        controller->starved = true;
        stop(controller);
        return;
    }

    // The fine tube: the profile's PID on the forecast's error, within its envelope; stopped by the reading alone, so
    // past the forecast's target it creeps at its least until the reading is within the threshold
    double error = controller->target - forecast(controller);
    if (!controller->held) {
        controller->fine_integral += error;
    }
    double last = controller->fine_last_known ? controller->fine_last_error : error;
    double derivative = derivative_of(controller, error, last, elapsed_ms);
    double asked = config->fine.kp * error + config->fine.ki * controller->fine_integral + config->fine.kd * derivative;
    double least = config->fine.least_rps;
    double top = config->fine.most_rps;
    if (config->forecast && controller->k_known && controller->k > 0.0) {
        // No more powder in the air than the room left
        double lag = lag_at(config, controller->fine_speed * controller->k);
        top = fmin(top, least + fmax(0.0, error) / (controller->k * lag));
    }
    controller->fine_rps = fmax(least, fmin(asked, top));
    controller->held = !(least < asked && asked < top);
    controller->last_sample_ms = now_ms;
    controller->fine_last_error = error;
    controller->fine_last_known = true;
    controller->coarse_last_error = coarse_error;
    controller->first_sample = false;
}


void charge_controller_resume(charge_controller_t *controller, double now_ms) {
    const charge_config_t *config = &controller->config;
    double now = now_ms / 1000.0;
    if (controller->room != NULL && controller->parcel > 0.0 && controller->last_tick_s > controller->parcel_start_s) {
        double speed = controller->parcel / (controller->last_tick_s - controller->parcel_start_s);
        parcel_keep(controller, controller->parcel_start_s, controller->parcel, controller->last_tick_s);
        air_add(controller, controller->parcel_start_s +
                            lag_at(config, speed * (controller->k_known ? controller->k : 0.0)), controller->parcel);
    }
    controller->parcel = 0.0;
    controller->parcel_start_s = now;
    controller->last_tick_s = now;
    controller->fine_speed = 0.0;
    controller->first_sample = true;
    // The motors stood through the pause: a back-off under way is over
    if (controller->backoff_on) {
        controller->coarse_rps = 0.0;
        controller->backoff_on = false;
    }
}


double charge_controller_verdict_after_s(const charge_controller_t *controller) {
    return lag_most(&controller->config) + controller->config.settle_s;
}


void charge_controller_at_rest(charge_controller_t *controller, double reading) {
    const charge_config_t *config = &controller->config;
    if (!controller->rest_known || controller->rest_cut) {
        return;
    }
    double quiet = controller->rest_quiet_s;
    double at_quiet = controller->rest_at_quiet;
    double k = controller->k_known ? controller->k : (controller->own_known ? controller->own : 0.0);
    // The fine turns not yet shown at the quiet: every parcel due after it, and the one being turned out
    double alone = controller->parcel + controller->rest_certain;
    for (int i = 0; i < controller->edge_count; i++) {
        const charge_parcel_t *parcel = &controller->room->edge[i];
        if (parcel_at_s(controller, parcel) + lag_at(config, parcel_speed(parcel) * k) > quiet) {
            alone += parcel->turns;
        }
    }
    if (alone >= REST_TURNS && reading > at_quiet) {
        if (controller->carry_count == CHARGE_CARRY_THROWS) {
            memmove(controller->carry, &controller->carry[1], (CHARGE_CARRY_THROWS - 1) * sizeof(double));
            controller->carry_count--;
        }
        controller->carry[controller->carry_count++] = (reading - at_quiet) / alone;
    }
}
