/* SPDX-License-Identifier: GPL-2.0-or-later */

/*
 * Shared wireless logic for boards with a 3-position switch (2.4G, OFF, BT), a battery, and a link driver (wireless.h).
 * Handles mode switching, channel keys, battery percentage display on the number row, low-battery tracking, indicator
 * state, and idle sleep. Called from redragon_sh68f90.c. Behavior and constants follow the K686 Pro port, which matches
 * the stock firmware.
 */

#include "redragon_sh68f90.h"
#include "led_pwm.h"
#include "usb_device.h"
#ifdef EEPROM_SH68F90_CODE_FLASH
#    include "eeprom_sh68f90_code_flash.h"
#endif

#if !defined(WIRELESS_INPUTS_FROM_LINK) && (!defined(WIRELESS_MODE_24G_PIN) || !defined(WIRELESS_MODE_BT_PIN) || !defined(WIRELESS_USB_POWER_PIN) || !defined(WIRELESS_CHARGE_PIN))
#    error "WIRELESS_MODE_24G_PIN, WIRELESS_MODE_BT_PIN, WIRELESS_USB_POWER_PIN, or WIRELESS_CHARGE_PIN is not defined"
#endif
#if defined(WIRELESS_IDLE_SLEEP_USB) && !defined(WIRELESS_INPUTS_FROM_LINK)
#    error "WIRELESS_IDLE_SLEEP_USB is defined without WIRELESS_INPUTS_FROM_LINK"
#endif
#if !defined(LED_FX_COLOR_HOOK)
#    error "LED_FX_COLOR_HOOK is not defined"
#endif

#ifndef WIRELESS_IDLE_SLEEP_MS
#    define WIRELESS_IDLE_SLEEP_MS 180000
#endif
#ifndef WIRELESS_BATTERY_LOW
#    define WIRELESS_BATTERY_LOW 30
#endif
#ifndef WIRELESS_BATTERY_CRITICAL
#    define WIRELESS_BATTERY_CRITICAL 10
#endif
#ifndef WIRELESS_BATTERY_RECOVERED
#    define WIRELESS_BATTERY_RECOVERED 40
#endif
#ifndef WIRELESS_CRITICAL_READINGS
#    define WIRELESS_CRITICAL_READINGS 10
#endif
#ifndef WIRELESS_RECOVERED_READINGS
#    define WIRELESS_RECOVERED_READINGS 5
#endif
#ifndef WIRELESS_PAIRING_POLLS
#    define WIRELESS_PAIRING_POLLS 8
#endif
#ifndef WIRELESS_CONNECTING_POLLS
#    define WIRELESS_CONNECTING_POLLS 25
#endif
#ifndef WIRELESS_NUMBER_ROW
#    define WIRELESS_NUMBER_ROW 1
#endif

/* Pins are polled every POLL_MS. Debounce thresholds (consecutive polls): SWITCH_POLLS for the mode switch (except at
 * startup, which takes effect immediately), POWER_POLLS for USB power, and CHARGE_LOW_POLLS / CHARGE_HIGH_POLLS for
 * low/high charge status. */
#define POLL_MS 10
#define SWITCH_POLLS 10
#define POWER_POLLS 5
#define CHARGE_LOW_POLLS 20
#define CHARGE_HIGH_POLLS 200

/* Channel keys: release before PAIR_HOLD_MS to connect; hold for PAIR_HOLD_MS to pair. */
#define PAIR_HOLD_MS 3000
#define CHANNEL_KEY_24G 4

/* The low-battery warning starts lit and toggles LOW_BLINK_CHANGES times, once every LOW_BLINK_POLLS polls. */
#define LOW_BLINK_CHANGES 10
#define LOW_BLINK_POLLS 16

/* At critical battery, the board sleeps immediately and returns to sleep CRITICAL_AWAKE_MS after each wake. During idle
 * sleep, the MCU wakes every SLEEP_POLL_MS to poll the USB power pin (it has no interrupt). */
#define CRITICAL_AWAKE_MS 1600
#define SLEEP_POLL_MS 10
_Static_assert(MCS51_POLL_COUNTS(SLEEP_POLL_MS) >= 1 && MCS51_POLL_COUNTS(SLEEP_POLL_MS) <= 0xFFFF, "SLEEP_POLL_MS: 1-6000");
/* P0.0 and P0.1 */
#define USB_PINS 0x03

#ifdef WIRELESS_INPUTS_FROM_LINK
__xdata uint8_t wireless_mode = WIRELESS_UNKNOWN;
#else
__xdata uint8_t wireless_mode = WIRELESS_OFF;
#endif
__xdata uint8_t wireless_bt_channel;
__xdata bool    wireless_usb_power;
__xdata bool    wireless_charging;
__xdata bool    wireless_battery_low;
__xdata bool    wireless_battery_critical;
__xdata uint8_t wireless_lit;
__xdata uint8_t wireless_indicator;

static host_driver_t *usb_driver;
static bool           usb_stopped;

static uint16_t poll_time;
#ifndef WIRELESS_INPUTS_FROM_LINK
static uint8_t switch_next = WIRELESS_OFF;
static uint8_t switch_count;
static uint8_t power_count;
static uint8_t charge_count;
#endif

static uint8_t  channel_key;
static uint16_t channel_key_time;
static bool     channel_key_paired;

static uint8_t readings_seen;
static uint8_t critical_count;
static uint8_t recovered_count;

static uint8_t link_blink_count;
static bool    link_blink_on;
static uint8_t low_blink_changes;
static uint8_t low_blink_polls;

static bool    battery_key;
static uint8_t light_percent = WIRELESS_NO_PERCENT;
static bool    light_off;

static uint32_t idle_time;
static uint32_t wake_time;
static uint8_t  last_state;

__attribute__((weak)) bool wireless_usb_at_radio_user(void) {
    return false;
}

#ifndef WIRELESS_INPUTS_FROM_LINK
static uint8_t switch_position(void) {
    return !gpio_read_pin(WIRELESS_MODE_24G_PIN) ? WIRELESS_24G : !gpio_read_pin(WIRELESS_MODE_BT_PIN) ? WIRELESS_BT : WIRELESS_OFF;
}
#endif

void wireless_stop_usb(void) {
    if (!usb_stopped) {
        usb_device_stop();
        usb_stopped = true;
    }
}

/* Release keys through the outgoing mode's driver. When switching to OFF, turn the link off only after releasing them.
 * With WIRELESS_INPUTS_FROM_LINK, the board stops USB itself once the link leaves wired mode. */
void wireless_set_mode(uint8_t mode) {
    if (mode == wireless_mode) {
        return;
    }
    clear_keyboard();
    channel_key = 0;
    idle_time   = timer_read32();
    if (mode != WIRELESS_OFF) {
#ifndef WIRELESS_INPUTS_FROM_LINK
        if (!wireless_usb_at_radio_user()) {
            wireless_stop_usb();
        }
#endif
        host_set_driver(&wireless_link_driver);
        wireless_link_connect(mode == WIRELESS_BT ? wireless_bt_channel : 0, false);
    } else {
        wireless_link_off();
        host_set_driver(usb_driver);
        if (usb_stopped) {
            usb_device_init();
            usb_stopped = false;
        }
    }
    wireless_mode = mode;
    wireless_lit  = mode != WIRELESS_OFF && !wireless_battery_critical;
}

#ifdef WIRELESS_INPUTS_FROM_LINK
void wireless_set_usb_power(bool on) {
    wireless_usb_power = on;
    idle_time          = timer_read32();
}
#endif

/* Channel 0 is 2.4G; 1-3 are BT1-BT3. The BT channel is saved. */
static void select_channel(uint8_t ch, bool pair) {
    if (ch && wireless_bt_channel != ch) {
        wireless_bt_channel = ch;
        redragon_save_settings();
    }
    wireless_link_connect(ch, pair);
}

void wireless_init(void) {
    if (wireless_bt_channel < 1 || wireless_bt_channel > 3) {
        wireless_bt_channel = 1;
    }
    wireless_link_init();
}

void wireless_key_pressed(void) {
    if (wireless_battery_low && !wireless_battery_critical) {
        low_blink_changes = LOW_BLINK_CHANGES;
        low_blink_polls   = 0;
    }
}

bool wireless_process_record(uint16_t keycode, keyrecord_t *record) {
    uint8_t key;

    switch (keycode) {
        case RD_BT1:
        case RD_BT2:
        case RD_BT3:
        case RD_24G:
            key = keycode - RD_BT1 + 1;
            if (record->event.pressed) {
                if (wireless_mode == (key == CHANNEL_KEY_24G ? WIRELESS_24G : WIRELESS_BT)) {
                    channel_key        = key;
                    channel_key_time   = timer_read();
                    channel_key_paired = false;
                }
            } else if (channel_key == key) {
                if (!channel_key_paired) {
                    select_channel(key == CHANNEL_KEY_24G ? 0 : key, false);
                }
                channel_key = 0;
            }
            return false;
        case RD_BATT:
            battery_key = record->event.pressed;
            return false;
    }
    return true;
}

/*
 * Battery state tracking (on battery in 2.4G or BT mode, using readings from the link driver):
 * - Low: a single reading below WIRELESS_BATTERY_LOW. Turns off key lighting.
 * - Critical: WIRELESS_CRITICAL_READINGS consecutive readings below WIRELESS_BATTERY_CRITICAL. Turns off all LEDs
 *   (wireless_lit) and enters idle sleep.
 * - Recovery: WIRELESS_RECOVERED_READINGS consecutive readings at or above WIRELESS_BATTERY_RECOVERED clear both
 *   states, as do USB power and OFF.
 */
static void battery_task(void) {
    uint8_t p        = wireless_link_reading;
    uint8_t critical = wireless_battery_critical;

    if (wireless_usb_power || wireless_mode == WIRELESS_OFF) {
        wireless_battery_low = false;
        critical             = false;
        critical_count       = 0;
        recovered_count      = 0;
        readings_seen        = wireless_link_readings;
    } else if (readings_seen != wireless_link_readings) {
        readings_seen = wireless_link_readings;
        if (p < WIRELESS_BATTERY_LOW) {
            wireless_battery_low = true;
        }
        if (p >= WIRELESS_BATTERY_CRITICAL) {
            critical_count = 0;
        } else if (critical_count < WIRELESS_CRITICAL_READINGS && ++critical_count == WIRELESS_CRITICAL_READINGS) {
            critical = true;
        }
        if (p < WIRELESS_BATTERY_RECOVERED) {
            recovered_count = 0;
        } else if (++recovered_count >= WIRELESS_RECOVERED_READINGS) {
            recovered_count      = 0;
            wireless_battery_low = false;
            critical             = false;
        }
    }
    if (critical != wireless_battery_critical) {
        wireless_battery_critical = critical;
        low_blink_changes         = 0;
        wireless_lit              = wireless_mode != WIRELESS_OFF && !critical;
    }
}

static void indicator_task(void) {
    uint8_t state = wireless_link_state;
    uint8_t half  = state == WIRELESS_LINK_PAIRING ? WIRELESS_PAIRING_POLLS : state == WIRELESS_LINK_CONNECTING ? WIRELESS_CONNECTING_POLLS : 0;
    uint8_t f     = 0;

    if (wireless_mode != WIRELESS_OFF && state >= WIRELESS_LINK_PAIRING && state <= WIRELESS_LINK_CONNECTED) {
        if (half) {
            f = WIRELESS_IND_LINK_BLINK;
            if (++link_blink_count >= half) {
                link_blink_count = 0;
                link_blink_on    = !link_blink_on;
            }
            if (link_blink_on) {
                f |= WIRELESS_IND_LINK_ON;
            }
        } else {
            f = WIRELESS_IND_LINK_ON;
        }
    }
    if (low_blink_changes) {
        f |= WIRELESS_IND_LOW_BLINK;
        if (!(low_blink_changes & 1)) {
            f |= WIRELESS_IND_LOW_ON;
        }
        if (++low_blink_polls >= LOW_BLINK_POLLS) {
            low_blink_polls = 0;
            low_blink_changes--;
        }
    }
    wireless_indicator = f;
    wireless_indicator_kb();
}

/*
 * While RD_BATT is held in 2.4G or BT mode, the number row overrides key lighting to show battery percentage. Key k (0
 * = Grave, 1-9 = 1-9, 10 = 0) represents k * 10%: keys at or below the current percent are fully lit, and the next key
 * shows the remainder in tenths (e.g., 87% lights Grave through 8 fully and 9 at 7/10). Colors span red (Grave) to
 * green (0) at hue k * 6.4 on led_fx's 192-step wheel. Partial brightness uses percent_val[f], which maps f tenths to
 * perceived brightness via CIE 1931 lightness. Targets the first NUMBER_KEYS LED columns in LED row
 * WIRELESS_NUMBER_ROW.
 */
#define NUMBER_KEYS 11
static __code const uint8_t key_red[NUMBER_KEYS]   = {255, 255, 255, 255, 255, 255, 207, 151, 103, 47, 0};
static __code const uint8_t key_green[NUMBER_KEYS] = {0, 48, 104, 152, 208, 255, 255, 255, 255, 255, 255};
static __code const uint8_t percent_val[11]        = {0, 3, 8, 16, 29, 47, 72, 104, 145, 195, 255};
/* Approximates a * b / 255 (exact at b = 0 and 255; up to 1 too high in between). */
#define SCALE8(a, b) ((uint8_t)(((uint16_t)(a) * (b) + (a)) >> 8))

/* Re-render key lighting whenever the output of led_fx_color() changes. */
static void light_task(void) {
    uint8_t p   = WIRELESS_NO_PERCENT;
    uint8_t off = wireless_battery_low || wireless_battery_critical;

    if (battery_key && wireless_mode != WIRELESS_OFF && !wireless_battery_critical) {
        p = wireless_link_percent;
    }
    if (p != light_percent || off != light_off) {
        light_percent = p;
        light_off     = off;
        led_fx_refresh();
    }
}

void led_fx_color(uint8_t slot, __data uint8_t *rgb) {
    uint8_t k, f, t, v;

    if (light_percent != WIRELESS_NO_PERCENT) {
        k = slot / LED_FX_ROWS;
        if (slot - k * LED_FX_ROWS == WIRELESS_NUMBER_ROW && k < NUMBER_KEYS) {
            t      = light_percent + 10;
            f      = t > k * 10 ? t - k * 10 : 0;
            v      = percent_val[f > 10 ? 10 : f];
            rgb[0] = SCALE8(key_red[k], v);
            rgb[1] = SCALE8(key_green[k], v);
            rgb[2] = 0;
            return;
        }
    } else if (!light_off) {
        return;
    }
    rgb[0] = 0;
    rgb[1] = 0;
    rgb[2] = 0;
}

#ifdef WIRELESS_INPUTS_FROM_LINK
static void idle_sleep(void) {
    wireless_idle_sleep_kb();
    idle_time = timer_read32();
    wake_time = idle_time;
}
#else
static uint8_t sleep_power_count;

static bool idle_sleep_poll(void) {
    if (LED_PWM_KEY_WOKE()) {
        return true;
    }
    if (!gpio_read_pin(WIRELESS_USB_POWER_PIN)) {
        sleep_power_count = 0;
        return false;
    }
    return ++sleep_power_count >= POWER_POLLS;
}

/*
 * Put the link to sleep first, then idle the MCU at 128 kHz (mcs51_idle_poll()) with LEDs and key scanning off, all
 * strobes low, and key wake enabled on INT4 (led_pwm.h). USB pins are set as low outputs (matching stock firmware), and
 * wireless_sleep_kb() configures board-specific pins. Any key already held on entry is already pulling its input low,
 * so waking requires pressing another key or releasing and re-pressing it. Detecting USB power for POWER_POLLS
 * consecutive polls also exits sleep.
 */
static void idle_sleep(void) {
    uint8_t ien0, ien1, row;

    clear_keyboard();
    wireless_link_sleep();
    /* Skip sleep if a key changed during wireless_link_sleep(): matrix_get_row() still holds the previous scan, while
     * led_pwm_keys has the key state from the latest LED phase. */
    for (row = 0; row < MATRIX_ROWS; row++) {
        if (matrix_get_row(row) != led_pwm_keys[row]) {
            break;
        }
    }
    if (row == MATRIX_ROWS) {
        ien0 = IEN0;
        ien1 = IEN1;
        IEN0 = 0;
        IEN1 = 0;
        led_pwm_sleep(true);
        P0 &= (uint8_t)~USB_PINS;
        P0CR |= USB_PINS;
        wireless_sleep_kb(true);
        sleep_power_count = 0;
        mcs51_idle_poll(MCS51_POLL_COUNTS(SLEEP_POLL_MS), idle_sleep_poll);
        wireless_sleep_kb(false);
        P0CR &= (uint8_t)~USB_PINS;
        led_pwm_wake();
        IEN1 = ien1;
        IEN0 = ien0;
    }
    wireless_link_wake();
    idle_time = timer_read32();
    wake_time = idle_time;
}
#endif

/* Defer idle sleep while an EEPROM save is pending or in progress; otherwise the save would stall until wake. */
#ifdef EEPROM_SH68F90_CODE_FLASH
#    define EEPROM_BUSY() eeprom_code_flash_busy()
#else
#    define EEPROM_BUSY() false
#endif

/*
 * Idle sleep applies in 2.4G and BT modes when the USB device is stopped (a keymap may keep USB running) and the board
 * is on battery, or on USB power if WIRELESS_IDLE_SLEEP_USB is defined. The board sleeps once WIRELESS_IDLE_SLEEP_MS
 * has passed since both the last key event (QMK input activity) and the last idle-timer reset (mode change, connection,
 * link activity, loss of USB power, or wake). At critical battery, it sleeps immediately and again CRITICAL_AWAKE_MS
 * after each wake.
 */
static void idle_task(void) {
    uint8_t state = wireless_link_state;

    if ((state == WIRELESS_LINK_CONNECTED && last_state != WIRELESS_LINK_CONNECTED) || wireless_link_activity) {
        idle_time              = timer_read32();
        wireless_link_activity = false;
    }
    last_state = state;
    if (wireless_mode == WIRELESS_OFF || !usb_stopped || EEPROM_BUSY()) {
        return;
    }
#ifndef WIRELESS_IDLE_SLEEP_USB
    if (wireless_usb_power) {
        return;
    }
#endif
    if (wireless_battery_critical ? timer_elapsed32(wake_time) >= CRITICAL_AWAKE_MS : timer_elapsed32(idle_time) >= WIRELESS_IDLE_SLEEP_MS && last_input_activity_elapsed() >= WIRELESS_IDLE_SLEEP_MS) {
        idle_sleep();
    }
}

#ifdef SH68F90_SUSPEND_POLL_MS
/* During USB suspend in OFF mode (usb_sleep()), the mode switch is debounced as in wireless_task(). A confirmed
 * switch change exits sleep so wireless_task() can switch modes immediately; a key press that woke the MCU also
 * exits sleep. */
bool sh68f90_sleep_poll_kb(void) {
    uint8_t pos;

    if (LED_PWM_KEY_WOKE()) {
        return true;
    }
    pos = switch_position();
    if (pos != switch_next) {
        switch_next  = pos;
        switch_count = 0;
    } else if (switch_count < SWITCH_POLLS && ++switch_count == SWITCH_POLLS) {
        return pos != wireless_mode;
    }
    return false;
}
#endif

void wireless_task(void) {
#ifndef WIRELESS_INPUTS_FROM_LINK
    uint8_t pos, level, low;
#endif

    if (!usb_driver) {
        usb_driver = host_get_driver();
#ifndef WIRELESS_INPUTS_FROM_LINK
        /* Accept the startup switch position immediately. Without a USB host, the USB controller reports suspend a few
         * milliseconds after boot; without this, the MCU would enter sleep (SH68F90_SUSPEND_SLEEP) and delay mode
         * selection for SWITCH_POLLS polls inside sleep. */
        switch_next  = switch_position();
        switch_count = SWITCH_POLLS;
        wireless_set_mode(switch_next);
#endif
    }
    if (channel_key && !channel_key_paired && timer_elapsed(channel_key_time) >= PAIR_HOLD_MS) {
        select_channel(channel_key == CHANNEL_KEY_24G ? 0 : channel_key, true);
        channel_key_paired = true;
    }

    if (timer_elapsed(poll_time) >= POLL_MS) {
        poll_time = timer_read();
#ifndef WIRELESS_INPUTS_FROM_LINK
        pos   = switch_position();
        level = gpio_read_pin(WIRELESS_USB_POWER_PIN);
        low   = !gpio_read_pin(WIRELESS_CHARGE_PIN);

        if (pos != switch_next) {
            switch_next  = pos;
            switch_count = 0;
        } else if (switch_count < SWITCH_POLLS) {
            switch_count++;
        }
        if (switch_count == SWITCH_POLLS) {
            wireless_set_mode(switch_next);
        }

        if (level == wireless_usb_power) {
            power_count = 0;
        } else if (++power_count >= POWER_POLLS) {
            wireless_usb_power = level;
            power_count        = 0;
            wireless_link_usb_power(level);
            if (!level) {
                idle_time = timer_read32();
            }
        }

        if (low == wireless_charging) {
            charge_count = 0;
        } else if (++charge_count >= (low ? CHARGE_LOW_POLLS : CHARGE_HIGH_POLLS)) {
            wireless_charging = low;
            charge_count      = 0;
        }
#endif

        battery_task();
        indicator_task();
        light_task();
        idle_task();
    }
    wireless_link_task();
}
