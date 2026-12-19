/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "k686_pro.h"
#include "led_pwm.h"

/* The switch pins P0.6 and P0.7 connect to GND at 2.4G and BT, and P7.5-P7.7 keep the levels of the stock firmware
 * (P7.7 is the charge status): the LED driver drives none of them. */
#define NOT_RESERVED(p, b) &&!(((p) == 0 && (b) >= 6) || ((p) == 7 && (b) >= 5))
_Static_assert(LED_PWM_ROWS == 6 && (1 LED_PWM_COLUMN_PINS(NOT_RESERVED)), "LED_PWM_ROWS: 6; LED_PWM_COLUMN_PINS: not P0.6, P0.7 or P7.5-P7.7");

/* Knob mode (saved with lighting settings): 0 = volume, 1 = key LED brightness */
__xdata uint8_t redragon_kb_settings[REDRAGON_KB_SETTINGS];
#define knob_light redragon_kb_settings[0]

/*
 * Configure all pins to match the stock firmware in wired mode (levels are written before directions):
 * - Key matrix rows (also LED columns): output, high.
 * - Six key inputs, knob (P0.3, P4.1), MAC/WIN switch (P0.4), and 3-position switch (P0.6, P0.7): input with pull-up
 *   (switch positions connect their pins to GND).
 * - LED channels (P1-P3): output, low.
 * - P4.4 (high with USB power) and P4.7 (from radio): input, no pull-up.
 * - P7.7 (low while charging): input with pull-up; P7.5 and P7.6: output, low.
 * - Radio lines (bk3632.c): TXD (P5.5) is output, high until the EUART sends its first byte; RXD (P5.6) and P0.2 are
 *   inputs without pull-ups.
 * - P0.0 and P0.1: USB pins.
 */
static void port_init(void) {
    P0    = 0x24;
    P0PCR = 0xF8;
    P0CR  = 0x20;
    P1    = 0x00;
    P1PCR = 0x3F;
    P1CR  = 0x3F;
    P2    = 0x00;
    P2PCR = 0x3F;
    P2CR  = 0x3F;
    P3    = 0x00;
    P3PCR = 0x3F;
    P3CR  = 0x3F;
    P4    = 0x6D;
    P4PCR = 0x6F;
    P4CR  = 0x6D;
    P5    = 0xA7;
    P5PCR = 0x9F;
    P5CR  = 0xA7;
    P6    = 0xFF;
    P6PCR = 0xFF;
    P6CR  = 0xFF;
    P7    = 0x10;
    P7PCR = 0xFF;
    P7CR  = 0x70;
}

/* Initialize the ports, then jump to the bootloader if Esc is held at power-up, before any other QMK code runs. Esc is
 * at strobe P6.0, input P7.0. */
void early_hardware_init_pre(void) {
    port_init();

    gpio_write_pin_low(PORT6_0);
    wait_us(50);
    if (!gpio_read_pin(PORT7_0)) {
        bootloader_jump();
    }
    gpio_write_pin_high(PORT6_0);
}

void keyboard_post_init_kb(void) {
    redragon_init();
    keyboard_post_init_user();
}

/* The volume and Mute codes of the knob keycodes are released at each key release in either mode, so that a mode
 * switch while a key is held does not leave a code pressed on the host. */
bool process_record_kb(uint16_t keycode, keyrecord_t *record) {
    if (!process_record_user(keycode, record) || !redragon_process_record(keycode, record)) {
        return false;
    }
    switch (keycode) {
        case K686_PRO_KNMD:
            if (record->event.pressed) {
                knob_light = !knob_light;
                redragon_save_settings();
            }
            return false;
        case K686_PRO_KNDN:
        case K686_PRO_KNUP:
            if (!record->event.pressed) {
                unregister_code(keycode == K686_PRO_KNDN ? KC_VOLD : KC_VOLU);
            } else if (knob_light) {
                led_fx_adjust(LED_FX_VAL, keycode == K686_PRO_KNDN);
                redragon_save_settings();
            } else {
                register_code(keycode == K686_PRO_KNDN ? KC_VOLD : KC_VOLU);
            }
            return false;
        case K686_PRO_KNPR:
            if (!record->event.pressed) {
                unregister_code(KC_MUTE);
            } else if (knob_light) {
                led_fx_adjust(LED_FX_ON, false);
                redragon_save_settings();
            } else {
                register_code(KC_MUTE);
            }
            return false;
    }
    return true;
}

/* The MAC/WIN switch (DIP switch 0) connects P0.4 to GND at MAC. The default layer is 2 at MAC, where layers 2 and 3
 * hold the stock firmware's MAC tables, and 0 at WIN. Win Lock is turned off at MAC, as in the stock firmware, whose
 * MAC Fn table has no Win Lock key. The change is saved, as it is for GU_TOGG. */
bool dip_switch_update_kb(uint8_t index, bool active) {
    if (!dip_switch_update_user(index, active)) {
        return false;
    }
    if (index == 0) {
        default_layer_set((layer_state_t)1 << (active ? 2 : 0));
        if (active && keymap_config.no_gui) {
            keymap_config.no_gui = false;
            eeconfig_update_keymap(&keymap_config);
        }
    }
    return true;
}

/* While the MCU sleeps in USB suspend, the LEDs and the key scan are off and P7.5 is high, as in the stock firmware's
 * wired suspend; the keys wake the MCU (led_pwm.h). */
void sh68f90_sleep_enter_kb(bool key_wake) {
    led_pwm_sleep(key_wake);
    gpio_write_pin_high(PORT7_5);
}

void sh68f90_sleep_exit_kb(void) {
    gpio_write_pin_low(PORT7_5);
    led_pwm_wake();
}

/* The indicators are lit for about 69 % of a phase, the stock firmware's lit time, whatever the lighting settings. */
#define INDICATOR_VAL 208

/* Num Lock and Caps Lock are LEDs at matrix row 14, column 0, on the red (PWM20) and blue (PWM22) channels, as in the
 * stock firmware, which drives nothing on the green channel (PWM21) there. */
#define LOCK_LED_SLOT (14 * LED_FX_ROWS + 0)

bool led_update_kb(led_t led_state) {
    bool res = led_update_user(led_state);

    if (res) {
        led_fx_set_color(LOCK_LED_SLOT, led_state.num_lock ? INDICATOR_VAL : 0, 0, led_state.caps_lock ? INDICATOR_VAL : 0);
    }
    return res;
}

/* The M LED (matrix row 11, column 5) shows link status in 2.4G and BT modes using the stock firmware's colors: white
 * for 2.4G, and blue, red, or green for BT1-BT3. It blinks while pairing or connecting, stays solid when connected, and
 * is off in OFF mode or without a link. Color bitmask: 1 = red, 2 = green, 4 = blue. */
#define MODE_LED_SLOT (11 * LED_FX_ROWS + 5)
static __code const uint8_t channel_colors[4] = {7, 4, 1, 2};
static uint8_t              mode_led;

/* Battery LED (matrix row 11, column 4): on USB power, it is red while charging and green otherwise (matching stock
 * firmware). On battery in 2.4G and BT modes, it matches the last number-row key lit by RD_BATT, and blinks red on key
 * presses when the battery is low. battery_led indexes battery_red and battery_green: index 0 is off, followed by the
 * colors for Grave and 1-0 (key_red and key_green in wireless.c) scaled to INDICATOR_VAL. */
#define BATTERY_LED_SLOT (11 * LED_FX_ROWS + 4)
#define BATTERY_LED_RED 1
#define BATTERY_LED_GREEN 11
static __code const uint8_t battery_red[BATTERY_LED_GREEN + 1]   = {0, 208, 208, 208, 208, 208, 208, 168, 123, 84, 38, 0};
static __code const uint8_t battery_green[BATTERY_LED_GREEN + 1] = {0, 0, 39, 84, 124, 169, 208, 208, 208, 208, 208, 208};
_Static_assert(INDICATOR_VAL == 208, "battery_red, battery_green: the key colors at INDICATOR_VAL");
static uint8_t battery_led;

void wireless_indicator_kb(void) {
    uint8_t f = wireless_indicator;
    uint8_t c = f & WIRELESS_IND_LINK_ON ? channel_colors[wireless_mode == WIRELESS_BT ? wireless_bt_channel : 0] : 0;

    if (c != mode_led) {
        mode_led = c;
        led_fx_set_color(MODE_LED_SLOT, c & 1 ? INDICATOR_VAL : 0, c & 2 ? INDICATOR_VAL : 0, c & 4 ? INDICATOR_VAL : 0);
    }

    c = 0;
    if (f & WIRELESS_IND_LOW_BLINK) {
        c = f & WIRELESS_IND_LOW_ON ? BATTERY_LED_RED : 0;
    } else if (wireless_usb_power) {
        c = wireless_charging ? BATTERY_LED_RED : BATTERY_LED_GREEN;
    } else if (wireless_mode != WIRELESS_OFF && wireless_link_percent != WIRELESS_NO_PERCENT) {
        c = wireless_link_percent + 9;
        c = c / 10 + 1;
    }
    if (c != battery_led) {
        battery_led = c;
        led_fx_set_color(BATTERY_LED_SLOT, battery_red[c], battery_green[c], 0);
    }
}

/* In idle sleep, P7.5 is high and P7.6 is low (matching stock firmware). To avoid current draw, pull-ups are disabled
 * on any of these pins that read low, leaving them as inputs: knob (P0.3, P4.1), MAC/WIN switch (P0.4), 3-position
 * switch (P0.6, P0.7), and charge status (P7.7). */
#define SLEEP_PULLUPS_P0 0xD8
#define SLEEP_PULLUPS_P4 0x02
#define SLEEP_PULLUPS_P7 0x80
static uint8_t sleep_p0pcr;
static uint8_t sleep_p4pcr;
static uint8_t sleep_p7pcr;

void wireless_sleep_kb(bool enter) {
    if (enter) {
        gpio_write_pin_high(PORT7_5);
        gpio_write_pin_low(PORT7_6);
        sleep_p0pcr = P0PCR;
        sleep_p4pcr = P4PCR;
        sleep_p7pcr = P7PCR;
        P0PCR       = sleep_p0pcr & (P0 | (uint8_t)~SLEEP_PULLUPS_P0);
        P4PCR       = sleep_p4pcr & (P4 | (uint8_t)~SLEEP_PULLUPS_P4);
        P7PCR       = sleep_p7pcr & (P7 | (uint8_t)~SLEEP_PULLUPS_P7);
    } else {
        P0PCR = sleep_p0pcr;
        P4PCR = sleep_p4pcr;
        P7PCR = sleep_p7pcr;
        gpio_write_pin_low(PORT7_5);
        gpio_write_pin(PORT7_6, !wireless_usb_power);
    }
}

/* P7.6 is low on USB power and high without it, as in the stock firmware. */
void housekeeping_task_kb(void) {
    redragon_task();
    gpio_write_pin(PORT7_6, !wireless_usb_power);
}
