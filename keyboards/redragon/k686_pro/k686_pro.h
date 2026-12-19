/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "redragon_sh68f90.h"

/* Keyboard keycodes (k686_pro.c):
 *   K686_KNMD             toggle knob mode between volume and key LED brightness (saved with lighting settings)
 *   K686_KNDN, K686_KNUP  knob down/up (encoder map): adjust volume or key LED brightness
 *   K686_KNPR             knob press: mute (volume mode) or toggle key LEDs (brightness mode)
 *   K686_VCMD             Voice Command consumer usage (0xCF) for F4 on the MAC base layer (no built-in QMK keycode)
 *   K686_BT1-K686_BT3     in BT mode: tap (< 3 s) to select BT channel 1-3, hold 3 s to pair
 *   K686_24G              in 2.4G mode: tap (< 3 s) to connect, hold 3 s to pair a receiver
 *   K686_BATT             in 2.4G/BT modes on battery: hold to show battery percentage on the number row
 *   K686_ATAB             Alt+Tab: holds Alt until its layer deactivates, or for 840 ms after the last release on the
 *                         base layer */
enum k686_keycodes {
    K686_KNMD = RD_KB_SAFE_RANGE,
    K686_KNDN,
    K686_KNUP,
    K686_KNPR,
    K686_VCMD,
    K686_BT1,
    K686_BT2,
    K686_BT3,
    K686_24G,
    K686_BATT,
    K686_ATAB,
};
