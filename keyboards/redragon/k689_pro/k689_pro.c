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

static void mode_led_set(bool red);

void keyboard_post_init_kb(void) {
    redragon_init();
    mode_led_set(false);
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

/* The M indicator is an RGB LED at matrix row 15, column 3, wired with green on PWM13, red on PWM14, and blue on PWM15,
 * so led_fx_set_color() takes (g, r, b) instead of (r, g, b). It reflects the charge status on P7.7, matching the stock
 * firmware on USB power with the switch at OFF: red while charging (P7.7 low), white otherwise. Because LEDs only light
 * while USB is configured (see led_pwm.h), M stays off without USB. P7.7 is polled every 10 ms and debounced over 20
 * consecutive low polls or 200 consecutive high polls. */
#define MODE_LED_SLOT (15 * LED_FX_ROWS + 3)
#define CHARGE_POLL_MS 10
#define CHARGE_LOW_POLLS 20
#define CHARGE_HIGH_POLLS 200

static uint16_t charge_poll_time;
static uint8_t  charge_count;
static bool     charging = false;

static void mode_led_set(bool red) {
    led_fx_set_color(MODE_LED_SLOT, red ? 0 : INDICATOR_VAL, INDICATOR_VAL, red ? 0 : INDICATOR_VAL);
}

void housekeeping_task_kb(void) {
    if (timer_elapsed(charge_poll_time) >= CHARGE_POLL_MS) {
        bool low = !gpio_read_pin(PORT7_7);

        charge_poll_time = timer_read();
        if (low == charging) {
            charge_count = 0;
        } else if (++charge_count >= (low ? CHARGE_LOW_POLLS : CHARGE_HIGH_POLLS)) {
            charging     = low;
            charge_count = 0;
            mode_led_set(charging);
        }
    }
    redragon_task();
}
