#include "eye_draw.h"

// Look: the iris fills the whole eye (as in real cats) with a radial gradient from the bright
// centre colour to the deep outer colour and a fine fibre texture, a dark rim, a vertical slit
// pupil with two highlights, eyelids that close to an almond. Behind smoky sunglasses: darker
// towards the top, two diagonal reflection streaks.
// Closed eye (empty bowl, blink): a calm lid line. Content after a meal: "^" arcs.
//
// Speed matters (ESP32-C6: 160 MHz, no FPU, the radio loop must not starve): integer only,
// no 64-bit math per pixel, every row only touches the span where something is visible.
// Edges are anti-aliased in 1/16 px.

#define RX 66          // eye half width
#define RY 64          // eye half height
#define RIM 4          // dark rim thickness
#define LIDW 3         // eyelid line thickness
#define ALM_A (RX + 2) // half width of the lid almond

// content "^": arc of a circle with round caps, opening downwards
#define ARC_R 48       // radius of the arc's centre line
#define ARC_T 13       // thickness
#define ARC_SIN 222    // half angle 60 deg: sin * 256
#define ARC_COS 128    //                    cos * 256
#define ARC_TOP 14     // highest point of the centre line above the eye centre

// closed eye: flat arc sagging downwards
#define CL_HW 50       // half width of the centre line
#define CL_SAG 7       // the middle hangs this much lower than the ends
#define CL_Y 2         // ends this much below the eye centre
#define CL_T 6         // thickness
#define CL_R ((CL_HW * CL_HW + CL_SAG * CL_SAG) / (2 * CL_SAG))
#define CL_SIN (CL_HW * 256 / CL_R)
#define CL_COS 246     // sqrt(1 - sin^2) * 256 for the values above

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static uint32_t isqrt32(uint32_t v)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return r;
}

// 0..256 coverage from a signed distance in 1/16 px (positive = inside)
static inline int cover(int d16) { return d16 <= -8 ? 0 : d16 >= 8 ? 256 : (d16 + 8) * 16; }

typedef struct { int r, g, b; } col_t;

static inline col_t C(eyed_rgb_t c) { col_t o = {c.r, c.g, c.b}; return o; }
// k/256 of a, the rest b
static inline __attribute__((always_inline)) col_t mix(col_t a, col_t b, int k)
{
    col_t o = {b.r + (((a.r - b.r) * k) >> 8), b.g + (((a.g - b.g) * k) >> 8), b.b + (((a.b - b.b) * k) >> 8)};
    return o;
}
static inline __attribute__((always_inline)) col_t scale(col_t a, int k)
{
    col_t o = {(a.r * k) >> 8, (a.g * k) >> 8, (a.b * k) >> 8};
    return o;
}
static inline uint16_t pack(col_t c, bool swap)
{
    uint16_t v = (uint16_t)(((clampi(c.r, 0, 255) & 0xF8) << 8) | ((clampi(c.g, 0, 255) & 0xFC) << 3) | (clampi(c.b, 0, 255) >> 3));
    return swap ? (uint16_t)((v << 8) | (v >> 8)) : v;
}

// Coverage (0..256) of a thick circular arc with round caps.
// (x16, y16): pixel relative to the circle centre in 1/16 px; dir -1 = arc above the centre, +1 below.
static int arc_cover(int x16, int y16, int r16, int half_t16, int sn, int cs, int dir)
{
    const int ax = x16 < 0 ? -x16 : x16;
    int d;
    if (dir * y16 > 0 && ax * cs <= dir * y16 * sn) {
        d = (int)isqrt32((uint32_t)(x16 * x16 + y16 * y16)) - r16;
        if (d < 0) d = -d;
    } else {   // round cap at the nearer end
        const int ex = ax - r16 * sn / 256, ey = y16 - dir * r16 * cs / 256;
        d = (int)isqrt32((uint32_t)(ex * ex + ey * ey));
    }
    return cover(half_t16 - d);
}

// Soft round dot (highlight): coverage from the squared distance
static inline int dot_cover(int d2, int r)
{
    return clampi(((r * r - d2) * 128) / r + 128, 0, 256);
}

void eye_draw(uint16_t *buf, const eyed_pal_t *pal, const eyed_state_t *st, bool swap)
{
    const int cx = EYED_W / 2, cy = EYED_H / 2 + st->eoy;
    const col_t black = {0, 0, 0}, white = {255, 255, 255}, shine = {250, 250, 244};
    const col_t top = C(pal->top), bot = C(pal->bot), rimc = C(pal->rim), lidc = C(pal->lid);
    const int open = clampi(st->open, 0, 256), happy = clampi(st->happy, 0, 256);
    const int pw = st->pw < 1 ? 1 : st->pw;
    int ph = st->ph < 1 ? 1 : st->ph;
    const int pdx = st->pdx;
    const int irx = RX - RIM, iry = RY - RIM;
    // normalised ellipse terms for the iris gradient: (dx^2*KX + dy^2*KY) >> 16 == 256 on the iris edge
    const int KX = (256 << 16) / (irx * irx), KY = (256 << 16) / (iry * iry);
    // lids: the visible eye is an almond (intersection of two circles, as in the prototype)
    // with half width ALM_A and half height o = open * (RY + 4); fully open it is wider than the eye.
    const int o = (RY + 4) * open / 256;
    int64_t R2 = 0, cc = 0;   // circle radius^2 and centre distance, in 1/16 px units (per row only)
    if (o > 0) {
        const int64_t a16 = ALM_A * 16, o16 = (int64_t)o * 16;
        const int64_t R = (a16 * a16 + o16 * o16) / (2 * o16);
        R2 = R * R;
        cc = R - o16;
    }
    // a half-closed eye shows a shorter pupil that does not cut the slit in two. The pupil stays
    // visible down to the narrowest slit (a near-empty bowl keeps a begging look) and only
    // fades in the last few percent before the lid line takes over.
    if (ph > o * 3 / 4 + 4) ph = o * 3 / 4 + 4;
    const int pfade = clampi((open - 12) * 256 / 16, 0, 256);     // gone below 5 %, full from 11 %
    const int hfade = clampi((open - 40) * 256 / 40, 0, 256);     // highlights: full from 31 %
    // never wider than tall: in a narrow slit the pupil stays a round dot, not a lying oval
    const int pw16 = (pw < ph ? pw : ph) * pfade / 16;   // pupil half width in 1/16 px
    const int lid_k = (256 << 8) / (LIDW * 16);
    // overlays
    const int cl_a = happy >= 256 ? 0 : clampi((44 - open) * 256 / 44, 0, 256) * (256 - happy) / 256;
    const int arc_cy = cy - ARC_TOP + ARC_R;   // arc circle centre
    const int cl_cy = cy + CL_Y + CL_SAG - CL_R;
    const int arc_y0 = cy - ARC_TOP - ARC_T / 2 - 1, arc_y1 = arc_cy - ARC_R * ARC_COS / 256 + ARC_T / 2 + 1;
    const int arc_hw = ARC_R * ARC_SIN / 256 + ARC_T / 2 + 1;
    const int cl_y0 = cy + CL_Y - CL_T / 2 - 1, cl_y1 = cy + CL_Y + CL_SAG + CL_T / 2 + 1;
    const int cl_hw = CL_HW + CL_T / 2 + 1;
    // slanted upper lid (mood): a straight edge, in 1/16 px: y = by16 + bs16 * dx * nose / RX. Above it the lid.
    const int bm = clampi(st->brow < 0 ? -st->brow : st->brow, 0, 256);
    const int by16 = (cy - RY) * 16 + RY * 16 * 62 / 100 * bm / 256;               // middle: lid down to 62 % of the upper half
    const int bs16 = (st->brow > 0 ? 1 : -1) * (RY * 16 * 85 / 100) * bm / 256;    // steep: 85 % of the half height across a half width
    const int bnose = st->nose < 0 ? -1 : 1;

    for (int y = 0; y < EYED_H; y++) {
        uint16_t *row = &buf[y * EYED_W];
        const int dy = y - cy;
        // half width of the eye at this row (1/16 px)
        int xe16 = -1;
        if (dy > -RY && dy < RY) xe16 = (int)isqrt32((uint32_t)((RY * RY - dy * dy) * 256)) * RX / RY;
        // half width of the lid almond at this row (1/16 px), -1 = row fully covered
        int al16 = -1;
        if (o > 0) {
            const int64_t t16 = (int64_t)(dy < 0 ? -dy : dy) * 16 + 8 + cc;
            const int64_t d = R2 - t16 * t16;
            if (d > 0) al16 = (int)isqrt32((uint32_t)(d > 0xFFFFFFFFLL ? 0xFFFFFFFFLL : d));
        }
        // iris half width at this row (1/16 px): outside of it the dark rim
        int ix16 = -1;
        if (dy > -iry && dy < iry) ix16 = (int)isqrt32((uint32_t)((iry * iry - dy * dy) * 256)) * irx / iry;
        // pupil half width at this row (1/16 px)
        int pr16 = -1;
        if (pw16 > 0 && dy > -ph && dy < ph) pr16 = (int)isqrt32((uint32_t)((ph * ph - dy * dy) * 256)) * pw16 / (ph * 16);
        // horizontal span with something to draw
        int span = -1;
        if (xe16 >= 0 && al16 >= 0) span = ((al16 < xe16 ? al16 : xe16) >> 4) + 1;
        const bool row_arc = happy > 0 && y >= arc_y0 && y <= arc_y1;
        const bool row_cl = cl_a > 0 && y >= cl_y0 && y <= cl_y1;
        if (row_arc && arc_hw > span) span = arc_hw;
        if (row_cl && cl_hw > span) span = cl_hw;
        const int x0 = clampi(cx - span - 1, 0, EYED_W), x1 = clampi(cx + span + 1, 0, EYED_W);
        for (int x = 0; x < x0; x++) row[x] = 0;
        for (int x = x1; x < EYED_W; x++) row[x] = 0;
        if (span < 0) continue;
        // glasses tint: darker at the top; highlights and the overlays shine through more
        const int t = clampi(st->tint + (EYED_H / 2 - y) * 40 / EYED_H, 0, 250);
        const int keep = 256 - t, keep_glow = 256 - t / 3, keep_line = 256 - t / 2;
        const int dy2KY = dy * dy * KY, sref = dy * 4 / 5;
        const int h1y2 = (dy + 24) * (dy + 24), h2y2 = (dy - 22) * (dy - 22);   // highlight rows
        const bool row_h1 = hfade > 0 && h1y2 < 110, row_h2 = hfade > 0 && h2y2 < 30;

        for (int x = x0; x < x1; x++) {
            const int dx = x - cx;
            const int ax16 = (dx < 0 ? -dx : dx) * 16 + 8;
            col_t out = black;
            int vis = 0;
            if (xe16 >= 0 && al16 >= 0 && ax16 < xe16 + 8 && ax16 < al16 + 8) {
                vis = cover(xe16 - ax16) * cover(al16 - ax16) >> 8;   // eye outline x lid almond
                col_t c;
                const int px = dx - pdx;
                if (ax16 >= ix16) {
                    c = rimc;
                } else {
                    // radial iris: centre bright -> outer deep (relative to the pupil centre)
                    const int tr = clampi((px * px * KX + dy2KY) >> 16, 0, 256);
                    c = mix(bot, top, tr);
                    const int fib = ((dx * 7 + dy * 13 + (dx * dy >> 3)) & 15) - 8;   // fibres
                    c.r += fib; c.g += fib; c.b += fib / 2;
                    if (pr16 >= 0) {   // slit pupil
                        const int apx16 = (px < 0 ? -px : px) * 16 + 8;
                        if (apx16 < pr16 + 8) c = scale(c, 256 - cover(pr16 - apx16));
                    }
                }
                // eyelid line along the almond edge (only where the lid is inside the eye)
                const int d = al16 - ax16;
                if (al16 < xe16 && d < LIDW * 16) c = mix(c, lidc, clampi((d * lid_k) >> 8, 0, 256));
                if (bm) {   // mood lid: covered above the slanted edge, a lid line along it
                    const int db = y * 16 + 8 - (by16 + bs16 * dx * bnose / RX);
                    vis = vis * cover(db) >> 8;
                    if (db >= 0 && db < LIDW * 16) c = mix(c, lidc, clampi((db * lid_k) >> 8, 0, 256));
                }
                out = scale(c, vis * keep >> 8);
                // two highlights travelling with the pupil
                if (row_h1 || row_h2) {
                    const int h1x = px + 16, h2x = px - 13;
                    const int d1 = h1x * h1x + h1y2, d2 = h2x * h2x + h2y2;
                    int hl = 0;
                    if (row_h1 && d1 < 110) hl = dot_cover(d1, 9);
                    else if (row_h2 && d2 < 30) hl = dot_cover(d2, 4);
                    if (hl) out = mix(scale(shine, keep_glow), out, (hl * vis >> 8) * hfade >> 8);
                }
            }
            int ov = 0;
            if (row_cl && dx > -cl_hw && dx < cl_hw) {   // closed eye: lid line
                const int k = arc_cover(dx * 16, (y - cl_cy) * 16, CL_R * 16, CL_T * 8, CL_SIN, CL_COS, 1) * cl_a >> 8;
                if (k) { out = mix(scale(mix(bot, lidc, 200), keep_line), out, k); ov = k; }
            }
            if (row_arc && dx > -arc_hw && dx < arc_hw) {   // content "^"
                const int k = arc_cover(dx * 16, (y - arc_cy) * 16, ARC_R * 16, ARC_T * 8, ARC_SIN, ARC_COS, -1) * happy >> 8;
                if (k) { out = mix(scale(top, keep_glow), out, k); ov = ov > k ? ov : k; }
            }
            if (!vis && !ov) { row[x] = 0; continue; }   // dark glass
            // reflection on the glasses where the eye shines through
            const int s = dx + sref;
            if (s > -62 && s < -46) out = mix(white, out, 30);
            else if (s > -40 && s < -35) out = mix(white, out, 20);
            row[x] = pack(out, swap);
        }
    }
}
