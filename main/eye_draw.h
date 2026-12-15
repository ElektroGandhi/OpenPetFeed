// Per-pixel cat eye renderer for the "sunglasses" display (one eye per lens canvas).
// Plain C, no LVGL, integer math only (the ESP32-C6 has no FPU) - also compiled on the PC
// for previews (tools/eye_preview.c).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define EYED_W 144   // lens canvas size (one eye) - same RAM as the prototype (2 x 39 KB)
#define EYED_H 136

typedef struct { uint8_t r, g, b; } eyed_rgb_t;

typedef struct {
    eyed_rgb_t top;   // bright iris colour (centre)
    eyed_rgb_t bot;   // deep iris colour (outer iris)
    eyed_rgb_t rim;   // dark ring around the iris
    eyed_rgb_t lid;   // eyelid line
} eyed_pal_t;

typedef struct {
    int open;    // 0 = closed .. 256 = fully open (upper lid position)
    int pw, ph;  // pupil half width / half height in px (slit when pw is small)
    int pdx;     // pupil x offset in px
    int eoy;     // whole-eye y offset in px (bouncing)
    int tint;    // darkness of the glasses 0..250 (0 = clear)
    int happy;   // 0..256 blend into the content "^" arc (eye closed)
    int brow;    // since 1.10.7: slanted upper lid, -256..256. < 0 sad (falls towards the outside),
                 // > 0 angry (falls towards the nose), 0 = none
    int nose;    // side of the nose for this eye: +1 right, -1 left (left eye: +1)
} eyed_state_t;

// Renders one eye into buf (EYED_W x EYED_H RGB565). swap = byte-swapped RGB565
// (LVGL with CONFIG_LV_COLOR_16_SWAP).
void eye_draw(uint16_t *buf, const eyed_pal_t *pal, const eyed_state_t *st, bool swap);
