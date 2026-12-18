/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "redragon_sh68f90.h"
#include "led_pwm.h"
#ifdef EEPROM_SH68F90_CODE_FLASH
#    include "eeprom_sh68f90_code_flash.h"
#endif

_Static_assert(EECONFIG_KB_DATA_SIZE == LED_FX_SAVE_SIZE + REDRAGON_WIRELESS_SETTINGS + REDRAGON_KB_SETTINGS, "EECONFIG_KB_DATA_SIZE: LED_FX_SAVE_SIZE + REDRAGON_WIRELESS_SETTINGS + REDRAGON_KB_SETTINGS bytes");

/* QK_CLEAR_EEPROM was pressed with Ctrl held */
static bool clear_armed = false;

#ifdef REDRAGON_ALT_TAB_KEY
/* RD_ATAB state: Alt held, key held, layer_state at first press, and timestamp of last release. */
#    define ALT_TAB_TIMEOUT 840
static bool          alt_tab_active;
static bool          alt_tab_held;
static layer_state_t alt_tab_layers;
static uint16_t      alt_tab_time;
#endif

#ifdef REDRAGON_VOICE_KEY
/* HID Consumer usage ID for Voice Command (used by RD_VCMD). */
#    define VOICE_COMMAND 0x0CF
#endif

void redragon_save_settings(void) {
    __xdata uint8_t buf[LED_FX_SAVE_SIZE];

    led_fx_save(buf);
    eeconfig_update_kb_datablock(buf, 0, sizeof(buf));
#ifdef REDRAGON_WIRELESS
    eeconfig_update_kb_datablock(&wireless_bt_channel, LED_FX_SAVE_SIZE, 1);
#endif
#if REDRAGON_KB_SETTINGS > 0
    eeconfig_update_kb_datablock(redragon_kb_settings, LED_FX_SAVE_SIZE + REDRAGON_WIRELESS_SETTINGS, REDRAGON_KB_SETTINGS);
#endif
}

/* Called at startup, before keyboard_post_init_kb(), when the EEPROM has no valid eeconfig or data block: the
 * lighting settings are still the defaults of led_fx.c, and redragon_kb_settings[] is zero. */
void eeconfig_init_kb_datablock(void) {
    redragon_save_settings();
}

void redragon_init(void) {
    __xdata uint8_t buf[LED_FX_SAVE_SIZE];

    eeconfig_read_kb_datablock(buf, 0, sizeof(buf));
    led_fx_load(buf);
#if REDRAGON_KB_SETTINGS > 0
    eeconfig_read_kb_datablock(redragon_kb_settings, LED_FX_SAVE_SIZE + REDRAGON_WIRELESS_SETTINGS, REDRAGON_KB_SETTINGS);
#endif
#ifdef REDRAGON_WIRELESS
    eeconfig_read_kb_datablock(&wireless_bt_channel, LED_FX_SAVE_SIZE, 1);
    wireless_init();
#endif
}

/* Key presses for the lighting effects: the LED of the key at matrix row r, column c is in row c of LED column r.
 * Events from outside the matrix have no LED. */
bool pre_process_record_kb(uint16_t keycode, keyrecord_t *record) {
    if (record->event.pressed && record->event.key.row < MATRIX_ROWS) {
        led_fx_key_pressed(record->event.key.row * LED_FX_ROWS + record->event.key.col);
    }
#ifdef REDRAGON_WIRELESS
    if (record->event.pressed) {
        wireless_key_pressed();
    }
#endif
    return pre_process_record_user(keycode, record);
}

bool redragon_process_record(uint16_t keycode, keyrecord_t *record) {
#ifdef REDRAGON_WIRELESS
    if (!wireless_process_record(keycode, record)) {
        return false;
    }
#endif
    if (keycode >= RD_KMODE && keycode <= RD_KSPDD) {
        if (record->event.pressed) {
            bool reverse = get_mods() & MOD_MASK_SHIFT;
            if (keycode == RD_KVALD) {
                keycode = RD_KVAL;
                reverse = !reverse;
            } else if (keycode == RD_KSPDD) {
                keycode = RD_KSPD;
                reverse = !reverse;
            }
            led_fx_adjust(keycode - RD_KMODE, reverse);
            redragon_save_settings();
        }
        return false;
    }
    /* Only with Ctrl held at the press. On release, so that the key is up when the keyboard starts again. QMK's own
     * clear changes the EEPROM only in xRAM, and its soft reset comes before the delayed save. */
    if (keycode == QK_CLEAR_EEPROM || keycode == RD_KTOGC) {
        if (record->event.pressed) {
            clear_armed = (get_mods() & MOD_MASK_CTRL) != 0;
            if (!clear_armed && keycode == RD_KTOGC) {
                led_fx_adjust(LED_FX_ON, false);
                redragon_save_settings();
            }
        } else if (clear_armed) {
#ifdef REDRAGON_WIRELESS
            wireless_link_reset_bonds();
#endif
#ifdef EEPROM_SH68F90_CODE_FLASH
            eeprom_code_flash_clear();
#endif
            soft_reset_keyboard();
        }
        return false;
    }
#ifdef REDRAGON_ALT_TAB_KEY
    if (keycode == RD_ATAB) {
        if (record->event.pressed) {
            if (!alt_tab_active) {
                alt_tab_layers = layer_state;
                register_code(KC_LALT);
                alt_tab_active = true;
            }
            register_code(KC_TAB);
        } else {
            unregister_code(KC_TAB);
            alt_tab_time = timer_read();
        }
        alt_tab_held = record->event.pressed;
        return false;
    }
#endif
#ifdef REDRAGON_VOICE_KEY
    if (keycode == RD_VCMD) {
        host_consumer_send(record->event.pressed ? VOICE_COMMAND : 0);
        return false;
    }
#endif
    /* A keycode with a GUI modifier, such as LGUI(KC_L), sends it also while Win Lock is on: register_code16() adds
     * the keycode's modifiers without mod_config(), which removes GUI while keymap_config.no_gui is set. */
    if (IS_QK_MODS(keycode) && (QK_MODS_GET_MODS(keycode) & MOD_LGUI)) {
        if (record->event.pressed) {
            register_code16(keycode);
        } else {
            unregister_code16(keycode);
        }
        return false;
    }
    return true;
}

void redragon_task(void) {
#ifdef REDRAGON_ALT_TAB_KEY
    if (alt_tab_active && (alt_tab_layers ? (layer_state & alt_tab_layers) != alt_tab_layers : !alt_tab_held && timer_elapsed(alt_tab_time) >= ALT_TAB_TIMEOUT)) {
        unregister_code(KC_LALT);
        alt_tab_active = false;
    }
#endif
    led_fx_task();
#ifdef REDRAGON_WIRELESS
    wireless_task();
#endif
}

/* The LEDs are off in the bootloader; the PWM banks would otherwise keep running with the last column's duties. */
bool shutdown_kb(bool jump_to_bootloader) {
    if (!shutdown_user(jump_to_bootloader)) {
        return false;
    }
    led_pwm_stop();
    return true;
}
