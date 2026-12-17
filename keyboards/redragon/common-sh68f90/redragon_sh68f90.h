/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "quantum.h"
#include "led_fx.h"

/*
 * Shared code for Redragon SH68F90A keyboards: lighting keycodes and persistent lighting settings (see led_fx.h),
 * stored in QMK's EEPROM data block. Keyboard code calls these helpers from its *_kb hooks. redragon_sh68f90.c also
 * provides eeconfig_init_kb_datablock(), pre_process_record_kb(), and shutdown_kb().
 *
 * Define EECONFIG_KB_DATA_SIZE in config.h as LED_FX_SAVE_SIZE + REDRAGON_KB_SETTINGS.
 *
 * Optional config.h defines:
 *   REDRAGON_KB_SETTINGS      number of bytes in redragon_kb_settings[], stored after the lighting settings
 *   REDRAGON_ALT_TAB_KEY      enables the RD_ATAB keycode
 *   REDRAGON_VOICE_KEY        enables the RD_VCMD keycode
 */

/* Keycodes starting at QK_KB_0: lighting controls in led_fx.h order (key LEDs first, then side lights on 2-zone
 * boards); holding Shift steps backward. RD_KVALD and RD_KSPDD decrease key LED brightness and speed (Shift increases
 * them). RD_KTOGC toggles the key LEDs, or acts as QK_CLEAR_EEPROM when Ctrl is held. RD_ATAB sends Alt+Tab: the first
 * press holds Alt until the layer active on that press turns off, or for 840 ms after the last release if pressed on
 * the base layer. RD_VCMD sends the Voice Command consumer usage (0xCF), which QMK does not define. Keyboard-specific
 * keycodes start at RD_KB_SAFE_RANGE. */
enum redragon_keycodes {
    RD_KMODE = QK_KB_0,
    RD_KHUE,
    RD_KSAT,
    RD_KVAL,
    RD_KSPD,
    RD_KTOG,
#if LED_FX_ZONES > 1
    RD_SMODE,
    RD_SHUE,
    RD_SSAT,
    RD_SVAL,
    RD_SSPD,
    RD_STOG,
#endif
    RD_KVALD,
    RD_KSPDD,
    RD_KTOGC,
#ifdef REDRAGON_ALT_TAB_KEY
    RD_ATAB,
#endif
#ifdef REDRAGON_VOICE_KEY
    RD_VCMD,
#endif
    RD_KB_SAFE_RANGE
};

#ifndef REDRAGON_KB_SETTINGS
#    define REDRAGON_KB_SETTINGS 0
#endif
#if REDRAGON_KB_SETTINGS > 0
/* Defined by the keyboard, loaded by redragon_init(), and saved by redragon_save_settings(). */
extern __xdata uint8_t redragon_kb_settings[REDRAGON_KB_SETTINGS];
#endif

/* From keyboard_post_init_kb: loads the saved lighting settings and redragon_kb_settings[]. */
void redragon_init(void);
/* Writes the lighting settings and redragon_kb_settings[] to the EEPROM data block. */
void redragon_save_settings(void);
/* From process_record_kb: the lighting keycodes, each change written to the EEPROM data block; QK_CLEAR_EEPROM and
 * RD_KTOGC (pressed with Ctrl held, on release: clears QMK's EEPROM, then restarts the keyboard); and the keycodes
 * with a GUI modifier, which are sent also while Win Lock is on. Returns false for a key it has handled. */
bool redragon_process_record(uint16_t keycode, keyrecord_t *record);
/* From housekeeping_task_kb: the lighting effects. */
void redragon_task(void);
