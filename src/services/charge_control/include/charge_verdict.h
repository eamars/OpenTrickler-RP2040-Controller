#ifndef CHARGE_VERDICT_H_
#define CHARGE_VERDICT_H_
/*
 * A throw's verdict (ADR-026): the weight as the screen shows it, rounded to its decimals, against the target, good
 * when no further from it than the acceptance threshold. Counted in whole steps of those decimals, never as floats:
 * a weight exactly on the limit is judged the same at every target. In C with nothing of the RTOS in it, so the PC
 * build tests it.
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CHARGE_VERDICT_GOOD = 0,
    CHARGE_VERDICT_UNDER,
    CHARGE_VERDICT_OVER,
} charge_verdict_t;

/**
 * @brief A throw's verdict. A weight that is no number is under: never good.
 * @param target What was asked for.
 * @param weight The reading once it has settled.
 * @param acceptance The acceptance threshold: taken to 0.001, not rounded to the decimals shown.
 * @param decimals The decimals the screen shows, 2 or 3.
 */
charge_verdict_t charge_verdict(float target, float weight, float acceptance, int decimals);

/**
 * @brief The tolerance for the auto-tuner, whose own test is "less than": the largest miss the verdict passes and half
 * a step shown, so it counts as good the throws the verdict does.
 */
double charge_verdict_tolerance(float acceptance, int decimals);

#ifdef __cplusplus
}
#endif

#endif  // CHARGE_VERDICT_H_
