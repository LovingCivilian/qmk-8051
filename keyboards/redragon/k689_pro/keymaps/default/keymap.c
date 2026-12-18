/* SPDX-License-Identifier: GPL-2.0-or-later */

#include QMK_KEYBOARD_H

/* Layers 0-1 are for WIN mode, layers 2-3 for MAC mode (selected by the MAC/WIN switch in k689_pro.c). The two keys to
 * the right of Calc lock the screen (Win+L) and show the desktop (Win+D), even when Win Lock is active (see
 * redragon_sh68f90.c). */
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [0] = LAYOUT_fullsize_ansi(
        KC_ESC,  KC_F1,   KC_F2,   KC_F3,   KC_F4,   KC_F5,   KC_F6,   KC_F7,   KC_F8,   KC_F9,   KC_F10,  KC_F11,  KC_F12,  KC_PSCR, KC_SCRL, KC_PAUS, KC_MUTE, KC_CALC, LGUI(KC_L), LGUI(KC_D),
        KC_GRV,  KC_1,    KC_2,    KC_3,    KC_4,    KC_5,    KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_MINS, KC_EQL,  KC_BSPC, KC_INS,  KC_HOME, KC_PGUP, KC_NUM,  KC_PSLS, KC_PAST, KC_PMNS,
        KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,    KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_LBRC, KC_RBRC, KC_BSLS, KC_DEL,  KC_END,  KC_PGDN, KC_P7,   KC_P8,   KC_P9,   KC_PPLS,
        KC_CAPS, KC_A,    KC_S,    KC_D,    KC_F,    KC_G,    KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_QUOT, KC_ENT,  KC_P4,   KC_P5,   KC_P6,
        KC_LSFT, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,    KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_RSFT, KC_UP,   KC_P1,   KC_P2,   KC_P3,   KC_PENT,
        KC_LCTL, KC_LGUI, KC_LALT, KC_SPC,  KC_RALT, MO(1),   KC_APP,  KC_RCTL, KC_LEFT, KC_DOWN, KC_RGHT, KC_P0,   KC_PDOT
    ),
    /* Fn layer: Fn+Esc enters the bootloader; Fn+F1-F12 match the keycap legends (screen brightness down/up, Alt+Tab,
     * Win+H, Win+D, search, media controls, volume); Fn+Win toggles Win Lock; Fn+Ctrl+Backspace clears saved settings
     * and reboots. Lighting (hold Shift to reverse): Ins = mode, Home = hue, PgUp = saturation, Del = brightness, End =
     * speed, PgDn = on/off. Wireless: in BT, Fn+Q/W/E select BT1-BT3 (hold 3 s to pair); in 2.4G, Fn+R connects (hold 3
     * s to pair a receiver); in either mode, Fn+App shows the battery level on the number row. */
    [1] = LAYOUT_fullsize_ansi(
        QK_BOOT, KC_BRID, KC_BRIU, RD_ATAB, LGUI(KC_H), LGUI(KC_D), KC_WSCH, KC_MPRV, KC_MPLY, KC_MNXT, KC_MUTE, KC_VOLD, KC_VOLU, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, EE_CLR,  RD_KMODE, RD_KHUE, RD_KSAT, _______, _______, _______, _______,
        _______, RD_BT1,  RD_BT2,  RD_BT3,  RD_24G,  _______, _______, _______, _______, _______, _______, _______, _______, _______, RD_KVAL, RD_KSPD, RD_KTOG, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, GU_TOGG, _______, _______, _______, _______, RD_BATT, _______, _______, _______, _______, _______, _______
    ),
    /* MAC base layer, the MAC tables of the stock firmware: F1-F12 send screen brightness down and up, Ctrl+Up,
     * Voice Command, F11, GUI+Space, media keys, and volume. Left Win, Left Alt, Right Alt, and Right Ctrl send Left
     * Alt, Left GUI, Right GUI, and Right Alt. */
    [2] = LAYOUT_fullsize_ansi(
        KC_ESC,  KC_BRID, KC_BRIU, LCTL(KC_UP), RD_VCMD, KC_F11, LGUI(KC_SPC), KC_MPRV, KC_MPLY, KC_MNXT, KC_MUTE, KC_VOLD, KC_VOLU, KC_PSCR, KC_SCRL, KC_PAUS, KC_MUTE, KC_CALC, LGUI(KC_L), LGUI(KC_D),
        KC_GRV,  KC_1,    KC_2,    KC_3,    KC_4,    KC_5,    KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_MINS, KC_EQL,  KC_BSPC, KC_INS,  KC_HOME, KC_PGUP, KC_NUM,  KC_PSLS, KC_PAST, KC_PMNS,
        KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,    KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_LBRC, KC_RBRC, KC_BSLS, KC_DEL,  KC_END,  KC_PGDN, KC_P7,   KC_P8,   KC_P9,   KC_PPLS,
        KC_CAPS, KC_A,    KC_S,    KC_D,    KC_F,    KC_G,    KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_QUOT, KC_ENT,  KC_P4,   KC_P5,   KC_P6,
        KC_LSFT, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,    KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_RSFT, KC_UP,   KC_P1,   KC_P2,   KC_P3,   KC_PENT,
        KC_LCTL, KC_LALT, KC_LGUI, KC_SPC,  KC_RGUI, MO(3),   KC_APP,  KC_RALT, KC_LEFT, KC_DOWN, KC_RGHT, KC_P0,   KC_PDOT
    ),
    /* MAC Fn layer: layer 1 with F1-F12 on Fn+F1-F12 and without Win Lock */
    [3] = LAYOUT_fullsize_ansi(
        QK_BOOT, KC_F1,   KC_F2,   KC_F3,   KC_F4,   KC_F5,   KC_F6,   KC_F7,   KC_F8,   KC_F9,   KC_F10,  KC_F11,  KC_F12,  _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, EE_CLR,  RD_KMODE, RD_KHUE, RD_KSAT, _______, _______, _______, _______,
        _______, RD_BT1,  RD_BT2,  RD_BT3,  RD_24G,  _______, _______, _______, _______, _______, _______, _______, _______, _______, RD_KVAL, RD_KSPD, RD_KTOG, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, RD_BATT, _______, _______, _______, _______, _______, _______
    ),
};
