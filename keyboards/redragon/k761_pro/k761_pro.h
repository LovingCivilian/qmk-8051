/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "redragon_sh68f90.h"

/* Keyboard keycodes (k761_pro.c):
 *   K761_ATAB             Alt+Tab (stock Fn+F3); keeps Alt held until its layer deactivates, or for 840 ms after the
 *                         last release on the base layer
 *   K761_RLMD             toggle roller mode between volume and key LED brightness (saved with lighting settings)
 *   K761_RLDN, K761_RLUP  roller down/up (encoder map): adjust volume or key LED brightness
 *   K761_RLPR             roller press: tap to mute (volume mode) or toggle key LEDs (brightness mode); hold 2 s for
 *                         LCD date/time setup
 *   K761_VCMD             Voice Command consumer usage (0xCF) for F4 on the MAC base layer (no built-in QMK keycode)
 *   K761_BT1-K761_BT3     in BT mode: tap (< 3 s) to connect on BT1-BT3, hold 3 s to pair
 *   K761_24G              in 2.4G mode: tap (< 3 s) to connect, hold 3 s to pair a receiver
 *   K761_BATT             in 2.4G/BT modes: hold to show battery level on the number row
 */
enum k761_keycodes {
    K761_ATAB = RD_KB_SAFE_RANGE,
    K761_RLMD,
    K761_RLDN,
    K761_RLUP,
    K761_RLPR,
    K761_VCMD,
    K761_BT1,
    K761_BT2,
    K761_BT3,
    K761_24G,
    K761_BATT,
};
