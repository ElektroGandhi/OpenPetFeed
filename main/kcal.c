#include "kcal.h"

#include <math.h>

int32_t kcal_meal10(int32_t l10, int32_t r10, uint16_t kl10, uint16_t kr10)
{
    if (l10 < 0) l10 = 0;
    if (r10 < 0) r10 = 0;
    // g*10 * (kcal/100 g)*10 / 1000 = kcal*10; rounded
    int64_t v = (int64_t)l10 * kl10 + (int64_t)r10 * kr10;
    return (int32_t)((v + 500) / 1000);
}

uint32_t kcal_goal(uint16_t weight_g, uint8_t factor_pct)
{
    if (!weight_g || !factor_pct) return 0;
    double rer = 70.0 * pow(weight_g / 1000.0, 0.75);
    return (uint32_t)(rer * factor_pct / 100.0 + 0.5);
}
