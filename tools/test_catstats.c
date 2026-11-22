// Host test for main/catstats.c: reads "action secs l_from l_to r_from r_to" (grams*10) per line,
// prints the statistics as JSON. tools/test_catstats.sh compares them with the web app's formulas.
#include <stdio.h>
#include "catstats.h"

int main(void)
{
    catstats_t s;
    catstats_reset(&s);
    int a, secs, lf, lt, rf, rt;
    while (scanf("%d %d %d %d %d %d", &a, &secs, &lf, &lt, &rf, &rt) == 6)
        catstats_add(&s, (uint8_t)a, (uint16_t)secs, (int16_t)lf, (int16_t)lt, (int16_t)rf, (int16_t)rt);
    printf("{\"visits\":%u,\"meals\":%u,\"lid_cycles\":%u,\"sum_l\":%.1f,\"sum_r\":%.1f,\"min\":%.1f,\"max\":%.1f,"
           "\"avg_secs\":%.3f,\"longest\":%u}\n",
           s.visits, s.meals, s.lid_cycles, s.sum_l10 / 10.0, s.sum_r10 / 10.0, s.meals ? s.min_meal10 / 10.0 : 0,
           s.meals ? s.max_meal10 / 10.0 : 0, s.meals ? (double)s.secs_sum / s.meals : 0, s.secs_max);
    return 0;
}
