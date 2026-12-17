/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

/* K689 Pro LED positions for lighting effects (included by led_fx.c). */

/*
 * LED position along the zone (0-191), indexed by slot (matrix row * 6 + matrix column; LED rows 0-5 correspond to the
 * key rows). F_POS modes add this position to the hue (F_REV subtracts it), and F_MOVE modes shift the hue so colors
 * travel toward higher positions.
 * Keys: key-center x coordinate on a 22.75-unit-wide board (left to right), or 0 where there is no key.
 * LED_FX_SKIP: indicator LEDs driven by k689_pro.c (Num Lock, Caps Lock, and Scroll Lock at matrix row 14, column 3; M
 * at matrix row 15, column 3).
 */
static __code const uint8_t led_pos[LED_FX_COLUMNS * LED_FX_ROWS] = {
    // clang-format off
      4,   4,   6,   7,   9,   5, // matrix row 0
      0,  13,  17,  19,  23,  16, // matrix row 1
     21,  21,  25,  27,  32,  26, // matrix row 2
     30,  30,  34,  36,  40,   0, // matrix row 3
     38,  38,  42,  44,  49,   0, // matrix row 4
     46,  46,  51,  53,  57,  58, // matrix row 5
     59,  55,  59,  61,  65,   0, // matrix row 6
     68,  63,  68,  70,  74,   0, // matrix row 7
     76,  72,  76,  78,  82,  90, // matrix row 8
     84,  80,  84,  87,  91, 100, // matrix row 9
     97,  89,  93,  95,  99, 111, // matrix row 10
    105,  97, 101, 103,   0,   0, // matrix row 11
    114, 105, 110,   0,   0,   0, // matrix row 12
    122, 118, 120, 117, 115, 121, // matrix row 13
    135, 135, 135, LED_FX_SKIP,   0, 135, // matrix row 14
    143, 143, 143, LED_FX_SKIP, 143, 143, // matrix row 15
    152, 152, 152,   0,   0, 152, // matrix row 16
    162, 162, 162, 162, 162, 167, // matrix row 17
    171, 171, 171, 171, 171,   0, // matrix row 18
    179, 179, 179, 179, 179, 179, // matrix row 19
    188, 188, 188,   0, 188,   0, // matrix row 20
    // clang-format on
};
