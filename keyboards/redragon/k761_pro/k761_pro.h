/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "redragon_sh68f90.h"

/* Keyboard keycodes (k761_pro.c):
 *   K761_PRO_RLMD                 toggle roller mode between volume and key LED brightness (saved with lighting
 *                                 settings)
 *   K761_PRO_RLDN, K761_PRO_RLUP  roller down/up (encoder map): adjust volume or key LED brightness
 *   K761_PRO_RLPR                 roller press: tap to mute (volume mode) or toggle key LEDs (brightness mode); hold 2
 *                                 s for LCD date/time setup */
enum k761_pro_keycodes {
    K761_PRO_RLMD = RD_KB_SAFE_RANGE,
    K761_PRO_RLDN,
    K761_PRO_RLUP,
    K761_PRO_RLPR,
};
