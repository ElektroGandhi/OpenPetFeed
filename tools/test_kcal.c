// Prints kcal_meal10 / kcal_goal of main/kcal.c for a fixed set of inputs (one JSON line each);
// tools/test_kcal.mjs computes the same with the web app's formulas and compares.
#include <stdio.h>
#include "kcal.h"
int main(void)
{
    const int g10[][2] = {{0, 0}, {10, 0}, {86, 15}, {463, 0}, {1234, 999}, {5, 5}, {300, 0}, {1, 1}};
    const int k10[][2] = {{3750, 770}, {3750, 0}, {3560, 760}, {770, 0}, {4120, 860}, {2860, 3980}, {0, 0}, {9000, 9000}};
    printf("[");
    int first = 1;
    for (unsigned i = 0; i < sizeof g10 / sizeof g10[0]; i++)
        for (unsigned j = 0; j < sizeof k10 / sizeof k10[0]; j++) {
            printf("%s{\"l10\":%d,\"r10\":%d,\"kl10\":%d,\"kr10\":%d,\"k10\":%d}", first ? "" : ",", g10[i][0], g10[i][1], k10[j][0], k10[j][1],
                   (int)kcal_meal10(g10[i][0], g10[i][1], (uint16_t)k10[j][0], (uint16_t)k10[j][1]));
            first = 0;
        }
    const int w[] = {0, 800, 2500, 4500, 6200, 12000, 32000, 65000}, f[] = {0, 80, 100, 120, 140, 160, 180, 250};
    for (unsigned i = 0; i < sizeof w / sizeof w[0]; i++)
        for (unsigned j = 0; j < sizeof f / sizeof f[0]; j++)
            printf(",{\"w\":%d,\"f\":%d,\"goal\":%u}", w[i], f[j], (unsigned)kcal_goal((uint16_t)w[i], (uint8_t)f[j]));
    // since 1.8.0: ideal weight, factor and goal from the profile (species x neutered x activity x outdoor x age x BCS x feline BMI)
    const int pw[] = {0, 3900, 8000, 18000}, ages[] = {-1, 6, 60, 150}, bcs[] = {0, 3, 5, 7, 9};
    const int meas[][2] = {{0, 0}, {420, 140}, {380, 160}, {900, 50}};
    for (int sp = 0; sp < 2; sp++) for (int ne = 0; ne < 3; ne++) for (int ac = 0; ac < 3; ac++) for (int od = 0; od < 2; od++)
    for (unsigned a = 0; a < 4; a++) for (unsigned b = 0; b < 5; b++) for (unsigned m = 0; m < 4; m++) for (unsigned i = 0; i < 4; i++) {
        kcal_profile_t p = {.species = (uint8_t)sp, .neutered = (uint8_t)ne, .activity = (uint8_t)ac, .outdoor = (uint8_t)od,
                            .bcs = (uint8_t)bcs[b], .age_m = (int16_t)ages[a], .rib_mm = (uint16_t)meas[m][0], .leg_mm = (uint16_t)meas[m][1]};
        const uint16_t id = kcal_ideal_g((uint16_t)pw[i], &p);
        printf(",{\"p\":[%d,%d,%d,%d,%d,%d,%d,%d],\"pw\":%d,\"fat10\":%d,\"ideal\":%u,\"fac\":%u,\"auto\":%u}", sp, ne, ac, od, bcs[b], ages[a],
               meas[m][0], meas[m][1], pw[i], kcal_fat10(p.rib_mm, p.leg_mm), id, kcal_factor_pct(&p, (uint16_t)pw[i], id),
               (unsigned)kcal_goal_auto((uint16_t)pw[i], &p));
    }
    // since 1.10.0: fill targets (one can wet, the rest dry)
    const int fg[] = {0, 150, 232, 366, 900, 4000}, fc[] = {20, 70, 140, 500}, fw[] = {0, 650, 1010}, fd[] = {0, 3750, 4040};
    for (unsigned a = 0; a < 6; a++) for (unsigned b = 0; b < 4; b++) for (unsigned c = 0; c < 3; c++) for (unsigned d = 0; d < 3; d++) {
        uint16_t wg = 0, wk = 0, dg = 0, dk = 0;
        const bool ok = kcal_fill_split((uint32_t)fg[a], (uint16_t)fc[b], (uint16_t)fw[c], (uint16_t)fd[d], &wg, &wk, &dg, &dk);
        printf(",{\"fill\":[%d,%d,%d,%d],\"ok\":%d,\"r\":[%u,%u,%u,%u]}", fg[a], fc[b], fw[c], fd[d], ok, wg, wk, dg, dk);
    }
    // since 1.10.5: fill targets for now (rest of today)
    const int ng[] = {0, 228, 366}, ne[] = {0, 800, 1520, 2280, 4000}, nc[] = {70, 140}, nw[] = {0, 300, 700, 900}, nk[][2] = {{0, 3950}, {760, 3950}, {1010, 4020}};
    for (unsigned a = 0; a < 3; a++) for (unsigned b = 0; b < 5; b++) for (unsigned c = 0; c < 2; c++) for (unsigned d = 0; d < 4; d++) for (unsigned e = 0; e < 3; e++) {
        uint16_t wg = 0, dg = 0;
        const bool ok = kcal_fill_now((uint32_t)ng[a], ne[b], (uint16_t)nc[c], nw[d], (uint16_t)nk[e][0], (uint16_t)nk[e][1], &wg, &dg);
        printf(",{\"now\":[%d,%d,%d,%d,%d,%d],\"ok\":%d,\"r\":[%u,%u]}", ng[a], ne[b], nc[c], nw[d], nk[e][0], nk[e][1], ok, wg, dg);
    }
    printf("]\n");
    return 0;
}
