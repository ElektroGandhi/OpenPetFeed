// Host test for main/catstats.c: reads "t big chip action secs l_from l_to r_from r_to" (grams*10, net
// as sent to the web app; chip 0 = none, 1 = own cat, 2 = another cat) per line, oldest first, prints
// the statistics as JSON. Argument "named": the own cat's chip has a name (strange cats do not count).
// tools/test_catstats.sh compares them with the web app's formulas.
#include <stdio.h>
#include "catstats.h"

#include <string.h>

int main(int argc, char **argv)
{
    const int named = argc > 1 && !strcmp(argv[1], "named");
    catstats_t s;
    catstats_reset(&s);
    unsigned t;
    int big, chip, a, secs, lf, lt, rf, rt;
    while (scanf("%u %d %d %d %d %d %d %d %d", &t, &big, &chip, &a, &secs, &lf, &lt, &rf, &rt) == 9)   // same rule as catlog_rec_own
        catstats_add(&s, t, (uint8_t)a, (uint16_t)secs, big != 0, !named || chip != 2, lf, lt, rf, rt);
    uint32_t avg = 0;
    int fav = catstats_favourite(&s, &avg);
    printf("{\"visits\":%u,\"meals\":%u,\"lid_cycles\":%u,\"sum_l\":%.1f,\"sum_r\":%.1f,\"min\":%.1f,\"max\":%.1f,"
           "\"avg_secs\":%.3f,\"longest\":%u,\"fav\":%d,\"fav_avg\":%u}\n",
           s.visits, s.meals, s.lid_cycles, s.sum_l10 / 10.0, s.sum_r10 / 10.0, s.meals ? s.min_meal10 / 10.0 : 0,
           s.meals ? s.max_meal10 / 10.0 : 0, s.meals ? (double)s.secs_sum / s.meals : 0, s.secs_max, fav, (unsigned)avg);
    fprintf(stderr, "leer-Zyklen links %u rechts %u\n", (unsigned)s.empty_n[0], (unsigned)s.empty_n[1]);
    return 0;
}
