/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

/* K556 LED positions for lighting effects (included by led_fx.c). */

/*
 * Horizontal position (0-191, left to right) of each LED by slot (COM * 8 + group), taken from the key center x in
 * the 22.5u full-size layout (keyboard.json). Matrix position (row, col) maps to slot col * 8 + row (stock V0101
 * tables @0x30a7 and @0x3241). ISO and ABNT2 keys use their respective layout positions: ISO left of Z (slot 12),
 * ISO # (slot 99), ABNT2 left of Right Shift (slot 100), and numpad comma (slot 127). Lock indicators (slots 0x47
 * and 0x4F) are marked LED_FX_SKIP because redragon_ch555.c drives them.
 */
static __code const uint8_t led_pos[LED_FX_COLUMNS * LED_FX_ROWS] = {
    // clang-format off
      4,   4,   6,   7,  10,   5, 162,   0, // COM 0
     21,  13,  17,  19,  15,  16, 171,   0, // COM 1
     30,  21,  26,  28,  23,  27, 179,   0, // COM 2
     38,  30,  34,  36,  32,   0, 188,   0, // COM 3
     47,  38,  43,  45,  41,   0, 162,   0, // COM 4
     60,  47,  51,  53,  49,  59, 171,   0, // COM 5
     68,  55,  60,  62,  58,   0, 179,   0, // COM 6
     77,  64,  68,  70,  66,   0, 162,   0, // COM 7
     85,  73,  77,  79,  75,   0, 171, LED_FX_SKIP, // COM 8
     98,  81,  85,  87,  83,  91, 179, LED_FX_SKIP, // COM 9
    107,  90,  94,  96,  92, 101, 188,   0, // COM 10
    115,  98, 102, 105, 100, 112, 171,   0, // COM 11
    124, 107, 111, 113, 109, 123, 179,   0, // COM 12
    134, 119, 122, 118, 116, 134, 166,   0, // COM 13
    143, 134, 134, 151, 143, 143, 179,   0, // COM 14
    151, 143, 143, 151, 162, 151, 188, 188, // COM 15
    // clang-format on
};

/*
 * Key row (0-5, where 0 is the Esc row) for each LED slot, based on the key's top edge in keyboard.json. Numpad
 * comma (slot 127) goes in the row below numpad +, as on ABNT2 boards. Slots without a key use their group number.
 */
static __code const uint8_t led_row[LED_FX_COLUMNS * LED_FX_ROWS] = {
    // clang-format off
      0,   1,   2,   3,   4,   5,   1,   7, // COM 0
      0,   1,   2,   3,   4,   5,   1,   7, // COM 1
      0,   1,   2,   3,   4,   5,   1,   7, // COM 2
      0,   1,   2,   3,   4,   5,   1,   7, // COM 3
      0,   1,   2,   3,   4,   5,   2,   7, // COM 4
      0,   1,   2,   3,   4,   5,   2,   7, // COM 5
      0,   1,   2,   3,   4,   5,   2,   7, // COM 6
      0,   1,   2,   3,   4,   5,   3,   7, // COM 7
      0,   1,   2,   3,   4,   5,   3,   7, // COM 8
      0,   1,   2,   3,   4,   5,   3,   7, // COM 9
      0,   1,   2,   3,   4,   5,   2,   7, // COM 10
      0,   1,   2,   3,   4,   5,   4,   7, // COM 11
      0,   1,   2,   3,   4,   5,   4,   7, // COM 12
      0,   1,   2,   3,   4,   5,   5,   7, // COM 13
      0,   1,   2,   1,   4,   5,   5,   7, // COM 14
      0,   1,   2,   2,   4,   5,   4,   3, // COM 15
    // clang-format on
};
