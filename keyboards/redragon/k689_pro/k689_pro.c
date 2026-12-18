/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "k689_pro.h"
#include "led_pwm.h"

/* Ensure no LED strobe uses these non-LED pins: P0.2 (radio request), P0.3 and P0.4 (3-position switch, connecting one
 * to GND in 2.4G/BT), P4.1 and P7.5 (outputs held at stock firmware levels), P4.4 (USB power), P4.7 (radio busy), P5.5
 * and P5.6 (radio EUART), P7.6 (MAC/WIN switch, GND in MAC), and P7.7 (charge status). */
#define NOT_RESERVED(p, b) &&!(((p) == 0 && (b) >= 2 && (b) <= 4) || ((p) == 4 && ((b) == 1 || (b) == 4 || (b) == 7)) || ((p) == 5 && ((b) == 5 || (b) == 6)) || ((p) == 7 && (b) >= 5))
_Static_assert(LED_PWM_ROWS == 6 && (1 LED_PWM_COLUMN_PINS(NOT_RESERVED)), "LED_PWM_ROWS: 6; LED_PWM_COLUMN_PINS: not P0.2-P0.4, P4.1, P4.4, P4.7, P5.5, P5.6, or P7.5-P7.7");

/*
 * Configure every pin to match the stock firmware's wired-mode direction, pull-up, and level, except the radio lines.
 * Key matrix rows (also the LED columns) are outputs driven high, and the six key inputs are inputs with pull-ups. LED
 * channels on P1-P3, along with P4.1 and P7.5, are outputs driven low. The 3-position switch (P0.3, P0.4), MAC/WIN
 * switch (P7.6), and charge status (P7.7) are inputs with pull-ups; P4.4 (USB power) and P4.7 (radio busy) are inputs
 * without pull-ups. The radio lines match a stock wired session after its startup frames: TXD (P5.5) is an output
 * driven high, RXD (P5.6) and radio request (P0.2) are inputs without pull-ups, and nothing is sent to the radio. P0.0
 * and P0.1 are the USB pins. Write output levels before setting pin directions.
 */
static void port_init(void) {
    P0    = 0xE4;
    P0PCR = 0xF8;
    P0CR  = 0xE0;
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
    P4CR  = 0x6F;
    P5    = 0xA7;
    P5PCR = 0x9F;
    P5CR  = 0xA7;
    P6    = 0xFF;
    P6PCR = 0xFF;
    P6CR  = 0xFF;
    P7    = 0x10;
    P7PCR = 0xFF;
    P7CR  = 0x30;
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

bool process_record_kb(uint16_t keycode, keyrecord_t *record) {
    return process_record_user(keycode, record) && redragon_process_record(keycode, record);
}

/* The MAC/WIN switch (DIP switch 0) connects P7.6 to GND in MAC mode. The default layer is 2 in MAC mode (layers 2 and
 * 3 hold the stock firmware's MAC tables) and 0 in WIN mode. Switching to MAC turns off Win Lock to match the stock
 * firmware, whose MAC Fn table has no Win Lock key; this change is saved, just like GU_TOGG. */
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

/* During USB suspend, disable LEDs and key scanning and hold P4.1 high to match the stock firmware; key presses wake
 * the MCU (see led_pwm.h). */
void sh68f90_sleep_enter_kb(bool key_wake) {
    led_pwm_sleep(key_wake);
    gpio_write_pin_high(PORT4_1);
}

void sh68f90_sleep_exit_kb(void) {
    gpio_write_pin_low(PORT4_1);
    led_pwm_wake();
}

/* Indicators always use a fixed value of 208, regardless of the lighting settings. The stock firmware lights them for
 * 833-835 counts per phase (208 at 4 counts per step), and a given value produces the same frame duty cycle under both
 * timings. */
#define INDICATOR_VAL 208

/* Num Lock, Caps Lock, and Scroll Lock use PWM13, PWM14, and PWM15 at matrix row 14, column 3, matching the K689. */
#define LOCK_LED_SLOT (14 * LED_FX_ROWS + 3)

bool led_update_kb(led_t led_state) {
    bool res = led_update_user(led_state);

    if (res) {
        led_fx_set_color(LOCK_LED_SLOT, led_state.num_lock ? INDICATOR_VAL : 0, led_state.caps_lock ? INDICATOR_VAL : 0, led_state.scroll_lock ? INDICATOR_VAL : 0);
    }
    return res;
}

/*
 * The M indicator is an RGB LED at matrix row 15, column 3 (green = PWM13, red = PWM14, blue = PWM15), so
 * led_fx_set_color() takes (g, r, b). Colors match the stock firmware: green for 2.4G, and blue, cyan, and purple for
 * BT1-BT3. In order of precedence:
 * - Low battery (on battery power): red blink after a key press, otherwise off (matching stock firmware, which hides
 *   link state).
 * - Pairing or connecting (2.4G/BT): blink the channel color.
 * - USB power: red while charging; otherwise white when OFF, or the channel color in 2.4G/BT.
 * - Battery power: channel color while connected, otherwise off.
 * Color bitmask: 1 = red, 2 = green, 4 = blue.
 */
#define MODE_LED_SLOT (15 * LED_FX_ROWS + 3)
#define RED 1
#define GREEN 2
#define BLUE 4
#define WHITE 7
static __code const uint8_t channel_colors[4] = {GREEN, BLUE, GREEN | BLUE, RED | BLUE};
static uint8_t              mode_led          = 0xFF;

void wireless_indicator_kb(void) {
    uint8_t f       = wireless_indicator;
    uint8_t channel = channel_colors[wireless_mode == WIRELESS_BT ? wireless_bt_channel : 0];
    uint8_t c;

    if (f & WIRELESS_IND_LOW_BLINK) {
        c = f & WIRELESS_IND_LOW_ON ? RED : 0;
    } else if (wireless_battery_low) {
        c = 0;
    } else if (f & WIRELESS_IND_LINK_BLINK) {
        c = f & WIRELESS_IND_LINK_ON ? channel : 0;
    } else if (wireless_usb_power) {
        c = wireless_charging ? RED : wireless_mode == WIRELESS_OFF ? WHITE : channel;
    } else {
        c = f & WIRELESS_IND_LINK_ON ? channel : 0;
    }
    if (c != mode_led) {
        mode_led = c;
        led_fx_set_color(MODE_LED_SLOT, c & GREEN ? INDICATOR_VAL : 0, c & RED ? INDICATOR_VAL : 0, c & BLUE ? INDICATOR_VAL : 0);
    }
}

/* In idle sleep, set P4.1 high (matching stock firmware). To avoid current draw, disable pull-ups on any of the
 * following pins that read low, leaving them as inputs: 3-position switch (P0.3, P0.4), MAC/WIN switch (P7.6), and
 * charge status (P7.7). */
#define SLEEP_PULLUPS_P0 0x18
#define SLEEP_PULLUPS_P7 0xC0
static uint8_t sleep_p0pcr;
static uint8_t sleep_p7pcr;

void wireless_sleep_kb(bool enter) {
    if (enter) {
        gpio_write_pin_high(PORT4_1);
        sleep_p0pcr = P0PCR;
        sleep_p7pcr = P7PCR;
        P0PCR       = sleep_p0pcr & (P0 | (uint8_t)~SLEEP_PULLUPS_P0);
        P7PCR       = sleep_p7pcr & (P7 | (uint8_t)~SLEEP_PULLUPS_P7);
    } else {
        P0PCR = sleep_p0pcr;
        P7PCR = sleep_p7pcr;
        gpio_write_pin_low(PORT4_1);
    }
}

void housekeeping_task_kb(void) {
    redragon_task();
}
