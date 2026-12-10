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

int kcal_fat10(uint16_t rib_mm, uint16_t leg_mm)
{
    if (!rib_mm || !leg_mm) return -1;
    const double rc = rib_mm / 10.0, lim = leg_mm / 10.0;
    const double bf = ((rc / 0.7062) - lim) / 0.9156 - lim;
    if (bf < 3.0 || bf > 70.0) return -1;
    return (int)(bf * 10.0 + 0.5);
}

uint16_t kcal_ideal_g(uint16_t weight_g, const kcal_profile_t *p)
{
    if (!weight_g) return 0;
    const int f10 = p->species == 0 ? kcal_fat10(p->rib_mm, p->leg_mm) : -1;
    double id = weight_g;
    if (f10 >= 0) id = weight_g * (1000.0 - f10) / 800.0;                                  // lean mass at 20 % fat
    else if (p->bcs >= 1 && p->bcs <= 9) id = weight_g * 100.0 / (100 + (p->bcs - 5) * 10);
    id += 0.5;
    return id > 65000 ? 65000 : (uint16_t)id;
}

uint8_t kcal_factor_pct(const kcal_profile_t *p, uint16_t weight_g, uint16_t ideal_g)
{
    const int dog = p->species == 1, young = p->age_m >= 0 && p->age_m < 12;
    int f;
    if (young) f = 250;                                                  // growing
    else {
        f = dog ? (p->neutered == 0 ? 180 : 160) : (p->neutered == 0 ? 140 : 120);
        if (p->age_m >= (dog ? 96 : 132)) f -= dog ? 20 : 10;           // senior: dog from 8, cat from 11 years
        if (p->activity == 0) f -= 20;
        else if (p->activity == 2) f += dog ? 40 : 20;
        if (!dog && p->outdoor) f += 10;
        // 5 % or more above the ideal weight: lose slowly (resting energy at the ideal weight * 0.8 cat / 1.0 dog)
        if (ideal_g && (uint32_t)ideal_g * 100u < (uint32_t)weight_g * 95u) f = dog ? 100 : 80;
    }
    return (uint8_t)(f < 80 ? 80 : f > 250 ? 250 : f);
}

uint32_t kcal_goal_auto(uint16_t weight_g, const kcal_profile_t *p)
{
    const uint16_t id = kcal_ideal_g(weight_g, p);
    return kcal_goal(id, kcal_factor_pct(p, weight_g, id));
}

bool kcal_fill_split(uint32_t goal, uint16_t can_g, uint16_t kcal10_wet, uint16_t kcal10_dry,
                     uint16_t *wet_g, uint16_t *wet_kcal, uint16_t *dry_g, uint16_t *dry_kcal)
{
    if (!kcal10_wet || !kcal10_dry) return false;
    const uint32_t wk = ((uint32_t)can_g * kcal10_wet + 500) / 1000;   // kcal of one can
    const uint32_t rest = goal > wk ? goal - wk : 0;
    uint32_t dg = (rest * 1000 + kcal10_dry / 2) / kcal10_dry;           // grams of dry food for the rest
    if (dg > 500) dg = 500;
    *wet_g = can_g;
    *wet_kcal = (uint16_t)wk;
    *dry_g = (uint16_t)dg;
    *dry_kcal = (uint16_t)((dg * kcal10_dry + 500) / 1000);
    return true;
}

bool kcal_fill_now(uint32_t goal, int32_t eaten_kcal10, uint16_t can_g, int32_t wet_eaten10, uint16_t kcal10_wet,
                   uint16_t kcal10_dry, uint16_t *wet_g, uint16_t *dry_g)
{
    if (!kcal10_wet || !kcal10_dry) return false;
    int32_t wl10 = (int32_t)can_g * 10 - (wet_eaten10 > 0 ? wet_eaten10 : 0);   // grams*10 of today's can still to eat
    if (wl10 < 0) wl10 = 0;
    const int32_t wg = (wl10 + 5) / 10;
    const int32_t rest10 = (int32_t)goal * 10 - (eaten_kcal10 > 0 ? eaten_kcal10 : 0) - (wg * kcal10_wet + 50) / 100;
    int32_t dg = rest10 > 0 ? (rest10 * 100 + kcal10_dry / 2) / kcal10_dry : 0;   // kcal*10 -> grams
    if (dg > 500) dg = 500;
    *wet_g = (uint16_t)wg;
    *dry_g = (uint16_t)dg;
    return true;
}
