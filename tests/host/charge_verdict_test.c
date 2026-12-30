/*
 * A throw's verdict and the fine tube's stop, each exactly on its limit and a step past it (ADR-026). Compared as
 * floats, a weight on the limit was good, or ended the throw, at about a third of the targets and not at the others.
 */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "charge_controller.h"
#include "charge_verdict.h"

static int failures = 0;


static void check(bool ok, const char *what) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    failures += ok ? 0 : 1;
}


// A weight as a scale's text gives it: the float nearest the decimal
static float weight_of(int count, int decimals) {
    char text[24];
    int scale = decimals == 3 ? 1000 : 100;
    snprintf(text, sizeof(text), "%d.%0*d", count / scale, decimals, count % scale);
    return strtof(text, NULL);
}


// Every target the digits show, by a prime step: `most` steps off good either way, one more over or under
static void on_the_limit(float acceptance, int decimals, int most, const char *what) {
    int wrong = 0;
    for (int count = 100; count + most + 1 <= 99999; count += 7) {
        float target = weight_of(count, decimals);
        wrong += charge_verdict(target, weight_of(count - most, decimals), acceptance, decimals) != CHARGE_VERDICT_GOOD;
        wrong += charge_verdict(target, weight_of(count + most, decimals), acceptance, decimals) != CHARGE_VERDICT_GOOD;
        wrong += charge_verdict(target, weight_of(count - most - 1, decimals), acceptance, decimals) != CHARGE_VERDICT_UNDER;
        wrong += charge_verdict(target, weight_of(count + most + 1, decimals), acceptance, decimals) != CHARGE_VERDICT_OVER;
    }
    check(wrong == 0, what);
}


// A scale with three decimals behind a screen with two: judged as shown, and the tuner's own "less than" counts the
// same throws (weights exactly halfway between two shown left out: their float falls either way)
static void as_the_tuner_counts(void) {
    static const float acceptances[] = {0.0f, 0.01f, 0.011f, 0.015f, 0.025f, 0.03f};
    int wrong = 0;
    for (int decimals = 2; decimals <= 3; decimals += 1) {
        for (size_t idx = 0; idx < sizeof(acceptances) / sizeof(acceptances[0]); idx += 1) {
            double tolerance = charge_verdict_tolerance(acceptances[idx], decimals);
            for (int count = 5000; count < 90000; count += 70) {
                float target = weight_of(count, 3);
                for (int off = -45; off <= 45; off += 1) {
                    if (decimals == 2 && abs(off) % 10 == 5) {
                        continue;
                    }
                    float weight = weight_of(count + off, 3);
                    bool good = charge_verdict(target, weight, acceptances[idx], decimals) == CHARGE_VERDICT_GOOD;
                    wrong += good != (fabs((double) weight - target) < tolerance);
                }
            }
        }
    }
    check(wrong == 0, "the tuner counts as good the throws the verdict does");
}


// Whether one reading ends a throw
static bool ends(float target, float threshold, float reading) {
    static charge_controller_t controller;
    charge_controller_init(&controller);
    memset(&controller.config, 0, sizeof(controller.config));
    controller.config.coarse_threshold = 5.0f;
    controller.config.fine_threshold = threshold;
    controller.config.fine.kp = 1.0f;
    controller.config.fine.least_rps = 0.1f;
    controller.config.fine.most_rps = 5.0f;
    controller.config.acceleration_rps2 = 100.0f;
    controller.config.lag_count = 1;
    controller.config.lag_flow_per_s[0] = 1.0f;
    controller.config.lag_s[0] = 0.8f;
    if (!charge_controller_start(&controller, NULL, target, 0.0)) {
        return false;
    }
    charge_controller_tick(&controller, 1.0);
    charge_controller_reading(&controller, 50.0, reading);
    return controller.done;
}


static void the_stop(void) {
    static const int thresholds[] = {0, 1, 2, 3, 4};
    int wrong = 0;
    for (size_t idx = 0; idx < sizeof(thresholds) / sizeof(thresholds[0]); idx += 1) {
        for (int count = 1000; count < 99999; count += 37) {
            float target = weight_of(count, 2);
            float threshold = weight_of(thresholds[idx], 2);
            wrong += !ends(target, threshold, weight_of(count - thresholds[idx], 2));
            wrong += ends(target, threshold, weight_of(count - thresholds[idx] - 1, 2));
        }
    }
    check(wrong == 0, "the fine tube stops exactly at its threshold at every target, and not a step before");
    check(ends(30.0f, 0.03f, weight_of(29970, 3)) && !ends(30.0f, 0.03f, weight_of(29969, 3)),
          "a scale's third decimal counts for the stop");
}


int main(void) {
    on_the_limit(0.0f, 2, 0, "acceptance 0: the target as shown alone");
    on_the_limit(0.01f, 2, 1, "acceptance 0.01 at two decimals");
    on_the_limit(0.011f, 2, 1, "acceptance 0.011 at two decimals, as 0.01");
    on_the_limit(0.025f, 2, 2, "acceptance 0.025 at two decimals: 0.02 good, 0.03 not");
    on_the_limit(0.03f, 2, 3, "acceptance 0.03 at two decimals");
    on_the_limit(0.01f, 3, 10, "acceptance 0.01 at three decimals");
    on_the_limit(0.011f, 3, 11, "acceptance 0.011 at three decimals");
    check(charge_verdict(30.0f, 29.989f, 0.01f, 2) == CHARGE_VERDICT_GOOD &&
          charge_verdict(30.0f, 29.986f, 0.01f, 2) == CHARGE_VERDICT_GOOD &&
          charge_verdict(30.0f, 29.984f, 0.01f, 2) == CHARGE_VERDICT_UNDER &&
          charge_verdict(30.0f, 29.989f, 0.01f, 3) == CHARGE_VERDICT_UNDER, "judged as the screen shows it");
    check(charge_verdict(30.0f, NAN, 0.03f, 2) == CHARGE_VERDICT_UNDER &&
          charge_verdict(30.0f, INFINITY, 0.03f, 2) == CHARGE_VERDICT_UNDER, "no number is never good");
    check(charge_verdict(29.12f, 29.125f, 0.0f, 2) == CHARGE_VERDICT_GOOD &&
          charge_verdict(29.38f, 29.375f, 0.0f, 2) == CHARGE_VERDICT_GOOD, "a half goes to the even step, as shown");
    as_the_tuner_counts();
    the_stop();
    printf("charge_verdict: %s\n", failures == 0 ? "passed" : "FAILED");
    return failures == 0 ? 0 : 1;
}
