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
    printf("]\n");
    return 0;
}
