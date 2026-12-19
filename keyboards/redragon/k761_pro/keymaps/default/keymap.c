/* SPDX-License-Identifier: GPL-2.0-or-later */

#include QMK_KEYBOARD_H

/* Layers 0 and 1 are used in WIN mode, and layers 2 and 3 in MAC mode (selected by the WIN/MAC switch; see k761_pro.c).
 * In volume mode, the roller adjusts volume and pressing it sends Mute. In brightness mode, it adjusts key LED
 * brightness and pressing it toggles the key LEDs (see k761_pro.h). */
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [0] = LAYOUT_fullsize_ansi(
        KC_ESC,  KC_F1,   KC_F2,   KC_F3,   KC_F4,   KC_F5,   KC_F6,   KC_F7,   KC_F8,   KC_F9,   KC_F10,  KC_F11,  KC_F12,  KC_PSCR, KC_SCRL, KC_PAUS, K761_PRO_RLPR,
        KC_GRV,  KC_1,    KC_2,    KC_3,    KC_4,    KC_5,    KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_MINS, KC_EQL,  KC_BSPC, KC_INS,  KC_HOME, KC_PGUP, KC_NUM,  KC_PSLS, KC_PAST, KC_PMNS,
        KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,    KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_LBRC, KC_RBRC, KC_BSLS, KC_DEL,  KC_END,  KC_PGDN, KC_P7,   KC_P8,   KC_P9,   KC_PPLS,
        KC_CAPS, KC_A,    KC_S,    KC_D,    KC_F,    KC_G,    KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_QUOT, KC_ENT,  KC_P4,   KC_P5,   KC_P6,
        KC_LSFT, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,    KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_RSFT, KC_UP,   KC_P1,   KC_P2,   KC_P3,   KC_PENT,
        KC_LCTL, KC_LGUI, KC_LALT, KC_SPC,  KC_RALT, MO(1),   KC_APP,  KC_RCTL, KC_LEFT, KC_DOWN, KC_RGHT, KC_P0,   KC_PDOT
    ),
    /* Fn layer:
     * - Fn+Esc: bootloader
     * - Fn+F1-F12: stock WIN functions (screen brightness, Alt+Tab, Win+H, Win+D, search, media, volume)
     * - Fn+Win: toggle Win Lock
     * - Fn+roller press: toggle roller between volume and key LED brightness
     * - Fn+Ctrl+Backspace: clear saved settings and reboot
     * - Fn+1-Fn+3: connect/pair BT1-BT3; Fn+4: connect/pair 2.4G (see k761_pro.h)
     * - Fn+App: show battery level
     * - Lighting (hold Shift to reverse): Ins = mode, Home = hue, PgUp = saturation, Del = brightness, End = speed,
     *   PgDn = on/off */
    [1] = LAYOUT_fullsize_ansi(
        QK_BOOT, KC_BRID, KC_BRIU, RD_ATAB, G(KC_H), G(KC_D), KC_WSCH, KC_MPRV, KC_MPLY, KC_MNXT, KC_MUTE, KC_VOLD, KC_VOLU, _______, _______, _______, K761_PRO_RLMD,
        _______, RD_BT1, RD_BT2, RD_BT3, RD_24G, _______, _______, _______, _______, _______, _______, _______, _______, EE_CLR,  RD_KMODE, RD_KHUE, RD_KSAT, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, RD_KVAL, RD_KSPD, RD_KTOG, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, GU_TOGG, _______, _______, _______, _______, RD_BATT, _______, _______, _______, _______, _______, _______
    ),
    /* MAC base layer (matches the stock firmware's MAC tables): F1-F12 send screen brightness down/up, Ctrl+Up, Voice
     * Command, F11, GUI+Space, media keys, and volume. Left Win, Left Alt, Right Alt, and Right Ctrl send Left Alt,
     * Left GUI, Right GUI, and Right Alt. */
    [2] = LAYOUT_fullsize_ansi(
        KC_ESC,  KC_BRID, KC_BRIU, C(KC_UP), RD_VCMD, KC_F11, G(KC_SPC), KC_MPRV, KC_MPLY, KC_MNXT, KC_MUTE, KC_VOLD, KC_VOLU, KC_PSCR, KC_SCRL, KC_PAUS, K761_PRO_RLPR,
        KC_GRV,  KC_1,    KC_2,    KC_3,    KC_4,    KC_5,    KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_MINS, KC_EQL,  KC_BSPC, KC_INS,  KC_HOME, KC_PGUP, KC_NUM,  KC_PSLS, KC_PAST, KC_PMNS,
        KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,    KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_LBRC, KC_RBRC, KC_BSLS, KC_DEL,  KC_END,  KC_PGDN, KC_P7,   KC_P8,   KC_P9,   KC_PPLS,
        KC_CAPS, KC_A,    KC_S,    KC_D,    KC_F,    KC_G,    KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_QUOT, KC_ENT,  KC_P4,   KC_P5,   KC_P6,
        KC_LSFT, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,    KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_RSFT, KC_UP,   KC_P1,   KC_P2,   KC_P3,   KC_PENT,
        KC_LCTL, KC_LALT, KC_LGUI, KC_SPC,  KC_RGUI, MO(3),   KC_APP,  KC_RALT, KC_LEFT, KC_DOWN, KC_RGHT, KC_P0,   KC_PDOT
    ),
    /* MAC Fn layer: same as layer 1, except Fn+F1-F12 send F1-F12 and Win Lock is omitted */
    [3] = LAYOUT_fullsize_ansi(
        QK_BOOT, KC_F1,   KC_F2,   KC_F3,   KC_F4,   KC_F5,   KC_F6,   KC_F7,   KC_F8,   KC_F9,   KC_F10,  KC_F11,  KC_F12,  _______, _______, _______, K761_PRO_RLMD,
        _______, RD_BT1, RD_BT2, RD_BT3, RD_24G, _______, _______, _______, _______, _______, _______, _______, _______, EE_CLR,  RD_KMODE, RD_KHUE, RD_KSAT, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, RD_KVAL, RD_KSPD, RD_KTOG, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, RD_BATT, _______, _______, _______, _______, _______, _______
    ),
};

#ifdef ENCODER_MAP_ENABLE
const uint16_t PROGMEM encoder_map[][NUM_ENCODERS][NUM_DIRECTIONS] = {
    [0] = { ENCODER_CCW_CW(K761_PRO_RLDN, K761_PRO_RLUP) }, // volume or key LED brightness (K761_PRO_RLMD)
    [1] = { ENCODER_CCW_CW(_______, _______) },
    [2] = { ENCODER_CCW_CW(K761_PRO_RLDN, K761_PRO_RLUP) },
    [3] = { ENCODER_CCW_CW(_______, _______) },
};
#endif
