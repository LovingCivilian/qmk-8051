/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

/* K686 Pro LED positions for lighting effects (included by led_fx.c). */

/*
 * Position of each LED along the zone (0-191), indexed by slot (matrix row * 6 + matrix column, where LED rows 0-5 are
 * the key rows). F_POS modes add this position to the hue (or subtract it with F_REV), and F_MOVE modes shift the hue
 * so colors travel toward higher positions.
 * Keys: scaled from each key's center x-coordinate across the 19.5-unit-wide board, increasing left to right; 0 where
 * there is no key.
 * LED_FX_SKIP: indicator LEDs driven by k686_pro.c (Num Lock and Caps Lock at matrix row 14, column 0; battery LED at
 * matrix row 11, column 4; mode LED at matrix row 11, column 5).
 */
static __code const uint8_t led_pos[LED_FX_COLUMNS * LED_FX_ROWS] = {
    // clang-format off
      5,   5,   7,   9,  11,   6, // matrix row 0
     17,  15,  20,  22,  27,  18, // matrix row 1
     27,  25,  30,  32,  37,  31, // matrix row 2
     37,  34,  39,  42,  47,   0, // matrix row 3
     47,  44,  49,  52,  57,   0, // matrix row 4
     59,  54,  59,  62,  66,  68, // matrix row 5
     69,  64,  69,  71,  76,   0, // matrix row 6
     79,  74,  79,  81,  86,   0, // matrix row 7
     89,  84,  89,  91,  96, 103, // matrix row 8
    101,  94,  98, 101, 106, 113, // matrix row 9
    111, 103, 108, 111, 116, 123, // matrix row 10
    121, 113, 118, 121, LED_FX_SKIP, LED_FX_SKIP, // matrix row 11
    130, 123, 128,   0,   0,   0, // matrix row 12
    143, 138, 140, 137, 129, 135, // matrix row 13
    LED_FX_SKIP,   0,   0,   0, 145, 145, // matrix row 14
    158, 158, 158, 158, 158, 155, // matrix row 15
    167, 167, 167, 167, 167, 167, // matrix row 16
    177, 177, 177, 177, 177, 177, // matrix row 17
    187, 187, 187,   0, 187,   0, // matrix row 18
    // clang-format on
};
