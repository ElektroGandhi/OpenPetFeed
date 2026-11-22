#include "catstats.h"

#include <string.h>

void catstats_reset(catstats_t *s) { memset(s, 0, sizeof *s); }

int32_t catstats_eaten10(int16_t l_from, int16_t l_to, int16_t r_from, int16_t r_to)
{
    return (l_from > l_to ? l_from - l_to : 0) + (r_from > r_to ? r_from - r_to : 0);
}

int catstats_is_meal(uint8_t action, int32_t eaten10) { return (action == 1 || action == 2) && eaten10 >= CATSTATS_EAT_MIN_G10; }

void catstats_add(catstats_t *s, uint8_t action, uint16_t secs, int16_t l_from, int16_t l_to, int16_t r_from, int16_t r_to)
{
    if (action == 1 || action == 2 || action == 5) s->lid_cycles++;
    if (action != 1 && action != 2) return;
    s->visits++;
    const int32_t dl = l_from > l_to ? l_from - l_to : 0, dr = r_from > r_to ? r_from - r_to : 0;
    const int32_t eat = dl + dr;
    if (eat < CATSTATS_EAT_MIN_G10) return;   // only sniffed
    if (s->meals == 0 || eat < s->min_meal10) s->min_meal10 = eat;
    if (s->meals == 0 || eat > s->max_meal10) s->max_meal10 = eat;
    s->meals++;
    s->sum_l10 += dl;
    s->sum_r10 += dr;
    s->secs_sum += secs;
    if (secs > s->secs_max) s->secs_max = secs;
}
