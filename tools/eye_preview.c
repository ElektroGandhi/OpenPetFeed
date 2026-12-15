// PC preview of the eye renderer: gcc -O2 -Imain tools/eye_preview.c main/eye_draw.c -o eye_preview
// ./eye_preview <outdir>  -> one PPM per state (320x172, both eyes as on the device)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "eye_draw.h"

#define W 320
#define H 172
#define SPACING 84   // eye centre distance from the screen centre (see ui_hub.c EYE_SPACING)

static const eyed_pal_t GREEN = {{0xc8, 0xf0, 0x7a}, {0x5f, 0xb8, 0x3a}, {0x2f, 0x6d, 0x22}, {0x1f, 0x3a, 0x16}};
static const eyed_pal_t AMBER = {{0xff, 0xd7, 0x5e}, {0xf0, 0x8a, 0x1c}, {0x9a, 0x4c, 0x12}, {0x45, 0x28, 0x0c}};

static void put(uint16_t *scr, const uint16_t *eye, int cx)
{
    int x0 = cx - EYED_W / 2, y0 = H / 2 - EYED_H / 2;
    for (int y = 0; y < EYED_H; y++)
        for (int x = 0; x < EYED_W; x++)
            if (x0 + x >= 0 && x0 + x < W) scr[(y0 + y) * W + x0 + x] = eye[y * EYED_W + x];
}

static void save(const char *dir, const char *name, const uint16_t *scr)
{
    char p[512];
    snprintf(p, sizeof p, "%s/%s.ppm", dir, name);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        unsigned char c[3] = {(unsigned char)((scr[i] >> 11) << 3), (unsigned char)(((scr[i] >> 5) & 63) << 2), (unsigned char)((scr[i] & 31) << 3)};
        fwrite(c, 1, 3, f);
    }
    fclose(f);
}

// prototype mapping: pw = 6 + (1-c)*8, ph = 38 (normal); excited pw 19, ph 33 - scaled to the larger iris (x 7/6)
static eyed_state_t st(int open256, int excited, int pdx, int happy)
{
    eyed_state_t s;
    memset(&s, 0, sizeof s);
    s.open = open256;
    s.pw = excited ? 19 * 7 / 6 : (6 + (256 - open256) * 8 / 256) * 7 / 6;
    s.ph = (excited ? 33 : 38) * 7 / 6;
    s.pdx = pdx;
    s.tint = excited ? 60 : 90;   // TINT_EXCITED / TINT_NORMAL in ui_hub.c
    s.happy = happy;
    return s;
}

// since 1.10.7: empty bowl and only sniffing - sad (-1), after 10 times angry (+1); same values as ui_hub.c eye_mood
static eyed_state_t mood(int angry, int nose)
{
    eyed_state_t s = st(256, 0, 0, 0);   // fully open: the slanted lid alone makes the face
    s.brow = angry > 0 ? 230 : -210;
    s.nose = nose;
    if (angry > 0) s.pw = 4 * 7 / 6;                  // narrow slits
    else { s.pw = 14 * 7 / 6; s.ph = 30 * 7 / 6; }   // big dark pupils
    return s;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    if (!strcmp(dir, "--bench")) {   // render speed: ./eye_preview --bench N
        static uint16_t e[EYED_W * EYED_H];
        int n = argc > 2 ? atoi(argv[2]) : 1000;
        eyed_state_t a = st(256, 0, 0, 0), b = st(256, 1, 6, 0), c = st(0, 0, 0, 256);
        for (int i = 0; i < n; i++) {
            eye_draw(e, &GREEN, i % 3 == 0 ? &a : i % 3 == 1 ? &b : &c, true);
        }
        return e[EYED_W * EYED_H / 2] == 12345;
    }
    static uint16_t scr[W * H], eye[EYED_W * EYED_H];
    struct { const char *name; eyed_state_t l, r; const eyed_pal_t *rp; } cases[] = {
        {"1_voll", st(256, 0, 0, 0), st(256, 0, 0, 0), &AMBER},
        {"2_halb_links_voll_rechts", st(128, 0, 0, 0), st(256, 0, 0, 0), &AMBER},
        {"3_fast_leer", st(38, 0, 0, 0), st(90, 0, 0, 0), &AMBER},
        {"4_leer_rechts", st(200, 0, 0, 0), st(0, 0, 0, 0), &AMBER},
        {"4b_beide_leer", st(0, 0, 0, 0), st(0, 0, 0, 0), &AMBER},
        {"5_aufgeregt", st(256, 1, 6, 0), st(256, 1, -4, 0), &AMBER},
        {"6_solidaritaet", st(180, 0, 0, 0), st(180, 0, 0, 0), &GREEN},
        {"7_zufrieden", st(0, 0, 0, 256), st(0, 0, 0, 256), &AMBER},
        {"8_blinzeln", st(70, 0, 0, 0), st(70, 0, 0, 0), &AMBER},
        {"9_traurig", mood(-1, 1), mood(-1, -1), &AMBER},
        {"9b_wuetend", mood(1, 1), mood(1, -1), &AMBER},
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        memset(scr, 0, sizeof scr);
        eye_draw(eye, &GREEN, &cases[i].l, false);
        put(scr, eye, W / 2 - SPACING);
        eye_draw(eye, cases[i].rp, &cases[i].r, false);
        put(scr, eye, W / 2 + SPACING);
        save(dir, cases[i].name, scr);
    }
    return 0;
}
