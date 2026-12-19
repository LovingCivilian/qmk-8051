/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "redragon_sh68f90.h"

/* Keyboard keycodes (k686_pro.c):
 *   K686_PRO_KNMD                 toggle knob mode between volume and key LED brightness (saved with lighting settings)
 *   K686_PRO_KNDN, K686_PRO_KNUP  knob down/up (encoder map): adjust volume or key LED brightness
 *   K686_PRO_KNPR                 knob press: mute (volume mode) or toggle key LEDs (brightness mode)
 */
enum k686_pro_keycodes {
    K686_PRO_KNMD = RD_KB_SAFE_RANGE,
    K686_PRO_KNDN,
    K686_PRO_KNUP,
    K686_PRO_KNPR,
};
