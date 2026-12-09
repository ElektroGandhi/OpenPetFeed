// Continuity of the bowl readings (main/catstats.c catstats_continuity, since 1.10.4) with Milow's real events of
// 08./09.12.2026: before the fix 91 g counted, the bowls lost about 78 g.
#include <math.h>
#include <stdio.h>
#include "catstats.h"

static int fails;
#define CHECK(c, msg) do { if (c) printf("OK   %s\n", msg); else { printf("FEHL %s\n", msg); fails++; } } while (0)

int main(void)
{
    // action, l_from, l_to, r_from, r_to - oldest first, as the feeder sent them
    const struct { int a; float l0, l1, r0, r1; } ev[] = {
        {1, 0.0f, 0.0f, 2.5f, 0.0f}, {1, 0.0f, 0.0f, 2.5f, 0.0f},   // 08.12. evening: empty bowl reads 2.5 g at the start
        {1, 0.0f, 0.0f, 2.2f, 0.0f}, {1, 0.0f, 0.0f, 2.2f, 0.0f},   // 09.12. night
        {5, 0.0f, 72.6f, 2.2f, 19.6f},                               // 06:41 refill by hand
        {1, 72.6f, 51.4f, 23.2f, 18.5f}, {1, 51.5f, 40.7f, 22.2f, 10.6f}, {1, 40.7f, 30.1f, 11.9f, 5.5f},
        {1, 30.0f, 23.7f, 6.7f, 1.1f}, {1, 23.7f, 14.3f, 0.0f, 0.1f},
    };
    catstats_cont_t c = {0};
    float raw = 0, fixed = 0, night = 0;
    for (unsigned i = 0; i < sizeof ev / sizeof ev[0]; i++) {
        float l0 = ev[i].l0, r0 = ev[i].r0;
        if (ev[i].a == 1) raw += fmaxf(0, ev[i].l0 - ev[i].l1) + fmaxf(0, ev[i].r0 - ev[i].r1);
        catstats_continuity(&c, (uint8_t)ev[i].a, &l0, ev[i].l1, &r0, ev[i].r1);
        if (ev[i].a == 1) {
            const float e = fmaxf(0, l0 - ev[i].l1) + fmaxf(0, r0 - ev[i].r1);
            fixed += e;
            if (i < 4 && i > 0) night += e;
        }
    }
    printf("roh %.1f g, korrigiert %.1f g\n", raw, fixed);
    CHECK(fabsf(raw - 96.0f) < 0.05f, "roh wie bisher gezählt: 96,0 g (zwei Besuche 08.12. abends + 09.12.)");
    CHECK(night == 0, "leere Schale, die beim Öffnen 2,2-2,5 g zeigt: nichts gefressen");
    CHECK(fabsf(fixed - 79.2f) < 0.05f, "korrigiert: 79,2 g (erster Besuch ohne Grundlage 2,5 g + 76,7 g; Schalen verloren 72,6-14,3 + 19,6-0,1 = 77,8 g)");
    // a refill without an event is not invented, a tare starts anew
    catstats_cont_t t = {.have = true, .l = 10, .r = 10};
    float l0 = 40, r0 = 40;
    catstats_continuity(&t, 6, NULL, 0, NULL, 0);
    catstats_continuity(&t, 1, &l0, 30, &r0, 30);
    CHECK(l0 == 40 && r0 == 40 && t.have && t.l == 30, "nach Tara: erster Besuch zählt roh, danach gilt die neue Grundlage");
    float a0 = 50, b0 = 5;
    catstats_cont_t u = {.have = true, .l = 20, .r = 8};
    catstats_continuity(&u, 5, &a0, 60, &b0, 9);
    CHECK(a0 == 50 && u.l == 60 && u.r == 9, "Auffüllen von Hand: Werte bleiben, das neue Gewicht ist die Grundlage");
    {   // refill while the cat holds the lid open: nothing counted, the refilled weight becomes the reference
        catstats_cont_t v = {.have = true, .l = 10, .r = 10};
        float f1 = 12, g1 = 10;                       // cat opens: reads 12 (leaning), wife adds food: 50 at the end
        catstats_continuity(&v, 1, &f1, 50, &g1, 10);
        const float e1 = fmaxf(0, f1 - 50) + fmaxf(0, g1 - 10);
        float f2 = 52, g2 = 10;                       // next visit: starts at 52 (leaning), eats down to 40
        catstats_continuity(&v, 1, &f2, 40, &g2, 10);
        const float e2 = fmaxf(0, f2 - 40) + fmaxf(0, g2 - 10);
        CHECK(e1 == 0 && v.l == 40 && e2 == 10, "Nachlegen während Milow die Klappe offen hat: 0 g gezählt, nächster Besuch zählt 50 - 40 = 10 g");
    }
    {   // Nina refills while Milow holds the lid open, then he eats: 5 g -> refilled to 50 (target 50) -> 30 g at the end
        catstats_cont_t w = {.have = true, .l = 5, .r = 5};
        float f = 6, g = 5;
        catstats_continuity(&w, 1, &f, 30, &g, 5);
        const uint8_t m1 = catstats_refill(&f, 30, 50), m2 = catstats_refill(&g, 5, 44);
        CHECK(m1 == 2 && f == 50 && m2 == 0 && w.l == 30, "Nachlegen bei offener Klappe, dann gefressen: geschätzt 50 - 30 = 20 g (Füllziel 50 g), markiert");
        float h = 5;
        CHECK(catstats_refill(&h, 30, 0) == 1 && h == 30, "ohne Füllziel: markiert, Menge unbekannt (0 g gezählt)");
        float k = 5;
        CHECK(catstats_refill(&k, 30, 25) == 1 && k == 30, "Füllziel unter dem Endgewicht: markiert, unbekannt");
        float m = 10;
        CHECK(catstats_refill(&m, 14, 50) == 0 && m == 10, "nur 4 g mehr: kein Nachlegen (Rauschen, Kinn auf der Schale)");
    }
    printf(fails ? "%d Fehler\n" : "alles ok\n", fails);
    return fails ? 1 : 0;
}
