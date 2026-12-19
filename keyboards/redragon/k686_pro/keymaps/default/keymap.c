/* SPDX-License-Identifier: GPL-2.0-or-later */

#include QMK_KEYBOARD_H

/* Layers 0 and 1 are used in WIN mode, and layers 2 and 3 in MAC mode (selected by the MAC/WIN switch; see k686_pro.c).
 * Pressing the knob sends Mute in volume mode, or toggles the key LEDs in brightness mode (k686_pro.h). Fn+F4 and Fn+F5
 * send Win+H and Win+D even while Win Lock is active (redragon_sh68f90.c). */
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [0] = LAYOUT_1800_ansi(
        KC_ESC,  KC_F1,   KC_F2,   KC_F3,   KC_F4,   KC_F5,   KC_F6,   KC_F7,   KC_F8,   KC_F9,   KC_F10,  KC_F11,  KC_F12,  KC_DEL,  KC_INS,  KC_PGUP, KC_PGDN, K686_PRO_KNPR,
        KC_GRV,  KC_1,    KC_2,    KC_3,    KC_4,    KC_5,    KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_MINS, KC_EQL,  KC_BSPC, KC_NUM,  KC_PSLS, KC_PAST, KC_PMNS,
        KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,    KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_LBRC, KC_RBRC, KC_BSLS, KC_P7,   KC_P8,   KC_P9,   KC_PPLS,
        KC_CAPS, KC_A,    KC_S,    KC_D,    KC_F,    KC_G,    KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_QUOT, KC_ENT,  KC_P4,   KC_P5,   KC_P6,
        KC_LSFT, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,    KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_RSFT, KC_UP,   KC_P1,   KC_P2,   KC_P3,   KC_PENT,
        KC_LCTL, KC_LGUI, KC_LALT, KC_SPC,  KC_RALT, MO(1),   KC_RCTL, KC_LEFT, KC_DOWN, KC_RGHT, KC_P0,   KC_PDOT
    ),
    /* Fn layer: Fn+Esc starts the bootloader, Fn+F1-F12 are the functions on the key caps (screen brightness down and
     * up, Alt+Tab, Win+H, Win+D, search, media keys, volume), Fn+P, [, ], ; and ' are Home, End, Scroll Lock, Print
     * Screen and Pause, Fn+Win turns Win Lock on and off, Fn+Ctrl+Backspace clears the saved settings and restarts the
     * keyboard and resets the radio's BT bonds, Fn+knob press switches the knob between volume and key LED brightness,
     * Fn+1-3 at BT select BT channel 1-3 (held 3 s: pair), Fn+4 at 2.4G connects (held 3 s: pairs a receiver),
     * Fn+Delete held at 2.4G and BT on battery shows the battery percent on the number row.
     * Lighting (Shift reverses): Ins mode, PgUp hue, PgDn saturation, Up and Down brightness, Right and Left speed,
     * Backspace on/off. */
    [1] = LAYOUT_1800_ansi(
        QK_BOOT, KC_BRID, KC_BRIU, RD_ATAB, LGUI(KC_H), LGUI(KC_D), KC_WSCH, KC_MPRV, KC_MPLY, KC_MNXT, KC_MUTE, KC_VOLD, KC_VOLU, RD_BATT, RD_KMODE, RD_KHUE, RD_KSAT, K686_PRO_KNMD,
        _______, RD_BT1, RD_BT2, RD_BT3, RD_24G, _______, _______, _______, _______, _______, _______, _______, _______, RD_KTOGC, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, KC_HOME, KC_END,  KC_SCRL, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, KC_PSCR, KC_PAUS, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, RD_KVAL, _______, _______, _______, _______,
        _______, GU_TOGG, _______, _______, _______, _______, _______, RD_KSPDD, RD_KVALD, RD_KSPD, _______, _______
    ),
    /* MAC base layer, the MAC tables of the stock firmware: F1-F12 send screen brightness down and up, Ctrl+Up,
     * Voice Command, F11, GUI+Space, media keys, and volume. Left Win, Left Alt, Right Alt, and Right Ctrl send Left
     * Alt, Left GUI, Right GUI, and Right Alt. */
    [2] = LAYOUT_1800_ansi(
        KC_ESC,  KC_BRID, KC_BRIU, LCTL(KC_UP), RD_VCMD, KC_F11, LGUI(KC_SPC), KC_MPRV, KC_MPLY, KC_MNXT, KC_MUTE, KC_VOLD, KC_VOLU, KC_DEL, KC_INS, KC_PGUP, KC_PGDN, K686_PRO_KNPR,
        KC_GRV,  KC_1,    KC_2,    KC_3,    KC_4,    KC_5,    KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_MINS, KC_EQL,  KC_BSPC, KC_NUM,  KC_PSLS, KC_PAST, KC_PMNS,
        KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,    KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_LBRC, KC_RBRC, KC_BSLS, KC_P7,   KC_P8,   KC_P9,   KC_PPLS,
        KC_CAPS, KC_A,    KC_S,    KC_D,    KC_F,    KC_G,    KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_QUOT, KC_ENT,  KC_P4,   KC_P5,   KC_P6,
        KC_LSFT, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,    KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_RSFT, KC_UP,   KC_P1,   KC_P2,   KC_P3,   KC_PENT,
        KC_LCTL, KC_LALT, KC_LGUI, KC_SPC,  KC_RGUI, MO(3),   KC_RALT, KC_LEFT, KC_DOWN, KC_RGHT, KC_P0,   KC_PDOT
    ),
    /* MAC Fn layer: layer 1 with F1-F12 on Fn+F1-F12 and without Win Lock */
    [3] = LAYOUT_1800_ansi(
        QK_BOOT, KC_F1,   KC_F2,   KC_F3,   KC_F4,   KC_F5,   KC_F6,   KC_F7,   KC_F8,   KC_F9,   KC_F10,  KC_F11,  KC_F12,  RD_BATT, RD_KMODE, RD_KHUE, RD_KSAT, K686_PRO_KNMD,
        _______, RD_BT1, RD_BT2, RD_BT3, RD_24G, _______, _______, _______, _______, _______, _______, _______, _______, RD_KTOGC, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, KC_HOME, KC_END,  KC_SCRL, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, KC_PSCR, KC_PAUS, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, RD_KVAL, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, RD_KSPDD, RD_KVALD, RD_KSPD, _______, _______
    ),
};

#ifdef ENCODER_MAP_ENABLE
const uint16_t PROGMEM encoder_map[][NUM_ENCODERS][NUM_DIRECTIONS] = {
    [0] = { ENCODER_CCW_CW(K686_PRO_KNDN, K686_PRO_KNUP) }, // volume or key LED brightness (K686_PRO_KNMD)
    [1] = { ENCODER_CCW_CW(_______, _______) },
    [2] = { ENCODER_CCW_CW(K686_PRO_KNDN, K686_PRO_KNUP) },
    [3] = { ENCODER_CCW_CW(_______, _______) },
};
#endif
