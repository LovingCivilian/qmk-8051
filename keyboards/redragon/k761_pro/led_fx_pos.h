/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

/* K761 Pro LED positions for lighting effects (included by led_fx.c). */

/*
 * Position of each LED along the zone (0-191), indexed by slot (matrix row * 6 + matrix column, where LED rows 0-5 are
 * the key rows). F_POS modes add this position to the hue (or subtract it with F_REV), and F_MOVE modes shift the hue
 * so colors travel toward higher positions.
 * Keys: scaled from each key's center x-coordinate across the 22.75-unit-wide layout in keyboard.json, increasing left
 * to right; 0 where there is no key.
 * LED_FX_SKIP: indicator LEDs driven by k761_pro.c (Num Lock, Caps Lock, and Scroll Lock at matrix row 14, column 3; M
 * LED at matrix row 16, column 3).
 */
static __code const uint8_t led_pos[LED_FX_COLUMNS * LED_FX_ROWS] = {
    // clang-format off
      4,   4,   6,   7,   9,   5, // matrix row 0
      0,  13,  17,  19,   0,  16, // matrix row 1
     21,  21,  25,  27,  23,  26, // matrix row 2
     30,  30,  34,  36,  32,   0, // matrix row 3
     38,  38,  42,  44,  40,   0, // matrix row 4
     46,  46,  51,  53,  49,  58, // matrix row 5
     59,  55,  59,  61,  57,   0, // matrix row 6
     68,  63,  68,  70,  65,   0, // matrix row 7
     76,  72,  76,  78,  74,  90, // matrix row 8
     84,  80,  84,  87,  82, 100, // matrix row 9
     97,  89,  93,  95,  91,   0, // matrix row 10
    105,  97, 101, 103,  99,   0, // matrix row 11
    114, 105, 110,   0,   0, 111, // matrix row 12
    122, 118, 120, 117, 115, 121, // matrix row 13
    135, 135, 135, LED_FX_SKIP,   0, 135, // matrix row 14
    143, 143, 143,   0, 143, 143, // matrix row 15
    152, 152, 152, LED_FX_SKIP,   0, 152, // matrix row 16
    188, 162, 162, 162, 162, 167, // matrix row 17
      0, 171, 171, 171, 171,   0, // matrix row 18
      0, 179, 179, 179, 179, 179, // matrix row 19
      0, 188, 188,   0, 188,   0, // matrix row 20
    // clang-format on
};
