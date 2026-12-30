/*
 * A throw's verdict (charge_verdict.h; ADR-026).
 */
#include "charge_verdict.h"

#include <math.h>
#include <stdbool.h>

#define THOUSANDTHS 1000.0


// To the nearest whole step, a half to the even one, as printf shows a weight. Not rint: on the RP2040 the maths
// library's own code lies in RAM, 350 bytes for it, and floor is the SDK's, in flash
static double nearest(double steps) {
    double down = floor(steps);
    double part = steps - down;
    bool odd = floor(down / 2.0) * 2.0 != down;
    return part > 0.5 || (part == 0.5 && odd) ? down + 1.0 : down;
}


static double steps_a_unit(int decimals) {
    return decimals == 3 ? 1000.0 : 100.0;
}


// The most whole steps shown a good throw may be off
static double steps_allowed(float acceptance, int decimals) {
    return floor(nearest((double) acceptance * THOUSANDTHS) / (THOUSANDTHS / steps_a_unit(decimals)));
}


charge_verdict_t charge_verdict(float target, float weight, float acceptance, int decimals) {
    if (!isfinite(weight)) {
        return CHARGE_VERDICT_UNDER;
    }
    // A float times 100 or 1000 is exact in a double
    double scale = steps_a_unit(decimals);
    double off = nearest((double) weight * scale) - nearest((double) target * scale);
    if (fabs(off) <= steps_allowed(acceptance, decimals)) {
        return CHARGE_VERDICT_GOOD;
    }
    return off > 0.0 ? CHARGE_VERDICT_OVER : CHARGE_VERDICT_UNDER;
}


double charge_verdict_tolerance(float acceptance, int decimals) {
    return (steps_allowed(acceptance, decimals) + 0.5) / steps_a_unit(decimals);
}
