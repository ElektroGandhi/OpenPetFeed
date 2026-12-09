#include "catstats.h"

#include <string.h>

void catstats_reset(catstats_t *s) { memset(s, 0, sizeof *s); }

static int32_t nz(int32_t v) { return v < 0 ? 0 : v; }

int32_t catstats_eaten10(bool big_bowl, int32_t l_from, int32_t l_to, int32_t r_from, int32_t r_to)
{
    l_from = nz(l_from); l_to = nz(l_to); r_from = nz(r_from); r_to = nz(r_to);
    if (big_bowl) { l_from += r_from; l_to += r_to; r_from = r_to = 0; }
    return (l_from > l_to ? l_from - l_to : 0) + (r_from > r_to ? r_from - r_to : 0);
}

int catstats_is_meal(uint8_t action, int32_t eaten10) { return (action == 1 || action == 2) && eaten10 >= CATSTATS_EAT_MIN_G10; }

static void track_empty(catstats_t *s, int b, uint32_t t, int32_t from, int32_t to)
{
    if (!t) return;
    if (to - from > CATSTATS_FILL_MIN_G10) {           // refilled
        s->fill_t[b] = t;
        s->fill_g10[b] = to;
        return;
    }
    int32_t thr = s->fill_g10[b] / 10 > CATSTATS_EMPTY_G10 ? s->fill_g10[b] / 10 : CATSTATS_EMPTY_G10;
    if (s->fill_t[b] && to <= thr) {                    // eaten empty
        if (t > s->fill_t[b]) {
            s->empty_n[b]++;
            s->empty_secs[b] += t - s->fill_t[b];
        }
        s->fill_t[b] = 0;
    }
}

void catstats_add(catstats_t *s, uint32_t unix_t, uint8_t action, uint16_t secs, bool big_bowl, bool own,
                  int32_t l_from, int32_t l_to, int32_t r_from, int32_t r_to)
{
    l_from = nz(l_from); l_to = nz(l_to); r_from = nz(r_from); r_to = nz(r_to);
    if (big_bowl) {                      // one bowl on both load cells
        l_from += r_from; l_to += r_to;
        r_from = r_to = 0;
    }
    if (action == 1 || action == 2 || action == 5) {
        s->lid_cycles++;
        track_empty(s, 0, unix_t, l_from, l_to);
        if (!big_bowl) track_empty(s, 1, unix_t, r_from, r_to);
    }
    if (action != 1 && action != 2) return;
    if (!own) return;                    // a strange cat: not in the own cat's visits and meals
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

int catstats_favourite(const catstats_t *s, uint32_t *avg_secs)
{
    uint64_t avg[2] = {0, 0};
    for (int b = 0; b < 2; b++)
        if (s->empty_n[b]) avg[b] = s->empty_secs[b] / s->empty_n[b];
    int fav = -1;
    if (s->empty_n[0] && s->empty_n[1]) fav = avg[1] < avg[0] ? 1 : 0;
    else if (s->empty_n[0]) fav = 0;
    else if (s->empty_n[1]) fav = 1;
    if (fav >= 0) {
        if (avg_secs) *avg_secs = (uint32_t)avg[fav];
        return fav;
    }
    if (avg_secs) *avg_secs = 0;
    if (s->sum_l10 + s->sum_r10 <= 0) return -1;
    return s->sum_r10 > s->sum_l10 ? 1 : 0;
}

void catstats_continuity(catstats_cont_t *c, uint8_t action, float *l_from, float l_to, float *r_from, float r_to)
{
    if (action == 6) { c->have = false; return; }        // the feeder zeroed its scale
    if (action != 1 && action != 2 && action != 5) return;   // only closing events carry from/to
    if (action != 5 && c->have) {
        if (*l_from > c->l) *l_from = c->l;
        if (*r_from > c->r) *r_from = c->r;
    }
    c->have = true;
    c->l = l_to;
    c->r = r_to;
}

uint8_t catstats_refill(float *from, float to, float target)
{
    if (to - *from < CATSTATS_REFILL_G) return 0;
    if (target > to) { *from = target; return 2; }
    *from = to;
    return 1;
}
