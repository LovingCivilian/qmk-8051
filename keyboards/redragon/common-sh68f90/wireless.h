/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "host_driver.h"
#include "action.h"

/* 3-position switch values, numbered to match the stock K686 Pro and K689 Pro firmware */
enum { WIRELESS_OFF, WIRELESS_24G, WIRELESS_BT };

/* Values for wireless_link_state. Link drivers may report other values, which are treated as no link. */
enum { WIRELESS_LINK_NONE, WIRELESS_LINK_PAIRING, WIRELESS_LINK_CONNECTING, WIRELESS_LINK_CONNECTED };

/* Value of wireless_link_percent when no battery percentage is available */
#define WIRELESS_NO_PERCENT 0xFF

/*
 * Link driver interface. Implemented by the board's link driver (bk3632.c) and called by this module (or directly by
 * the K686 Pro code). The BK3632 driver does not call back into this module.
 */

/* Host driver used in 2.4G and BT modes */
extern host_driver_t wireless_link_driver;
/* Link state for the selected channel in 2.4G and BT modes; WIRELESS_LINK_NONE when OFF */
extern __xdata uint8_t wireless_link_state;
/* Battery percentage for display, or WIRELESS_NO_PERCENT if unavailable */
extern __xdata uint8_t wireless_link_percent;
/* Raw battery percentage from the latest reading (unsmoothed, unlike wireless_link_percent), and the reading count
 * (wraps at 256) */
extern __xdata uint8_t wireless_link_reading;
extern __xdata uint8_t wireless_link_readings;
/* Set by the link driver on any frame that resets the idle timer; cleared by this module (or the K686 Pro code) */
extern __xdata bool wireless_link_activity;

/* Initializes the link at startup in the OFF state. */
void wireless_link_init(void);
/* Processes incoming frames from the link and sends the next outgoing frame. */
void wireless_link_task(void);
/* Selects a channel (0 for 2.4G, 1-3 for BT1-BT3) and starts pairing on it if pair is set. */
void wireless_link_connect(uint8_t channel, bool pair);
/* Turns the link off when switched to OFF, after any previously queued reports. */
void wireless_link_off(void);
/* Notifies the link driver whether the board is powered by USB. */
void wireless_link_usb_power(bool on);
/* Deletes the link's bonds before clearing settings and restarting the keyboard. */
void wireless_link_reset_bonds(void);
/* Called before and after idle sleep */
void wireless_link_sleep(void);
void wireless_link_wake(void);

/*
 * Wireless module (wireless.c). The board's config.h defines REDRAGON_WIRELESS (enabling the module's keycodes in
 * redragon_sh68f90.h and its calls from redragon_sh68f90.c), along with these pins:
 *   WIRELESS_MODE_24G_PIN    low in 2.4G mode
 *   WIRELESS_MODE_BT_PIN     low in BT mode
 *   WIRELESS_USB_POWER_PIN   high when powered by USB
 *   WIRELESS_CHARGE_PIN      low while charging
 * It also defines LED_FX_COLOR_HOOK (the module implements led_fx_color()) and adds wireless_lit to LED_PWM_LIT.
 * Optional settings and their defaults:
 *   WIRELESS_IDLE_SLEEP_MS          180000
 *   WIRELESS_BATTERY_LOW            30 (percent)
 *   WIRELESS_BATTERY_CRITICAL       10 (percent)
 *   WIRELESS_BATTERY_RECOVERED      40 (percent)
 *   WIRELESS_CRITICAL_READINGS      10
 *   WIRELESS_RECOVERED_READINGS     5
 *   WIRELESS_NUMBER_ROW             1 (LED row for Grave and 1-0 in LED columns 0-10)
 * The saved BT channel is stored as one byte in the keyboard's EEPROM data block, after the lighting settings.
 */

/* Current switch position (WIRELESS_OFF, WIRELESS_24G, WIRELESS_BT) and BT channel (1-3) */
extern __xdata uint8_t wireless_mode;
extern __xdata uint8_t wireless_bt_channel;
/* USB power, charging, and battery state tracked by wireless.c */
extern __xdata bool wireless_usb_power;
extern __xdata bool wireless_charging;
extern __xdata bool wireless_battery_low;
extern __xdata bool wireless_battery_critical;
/* 1 in 2.4G and BT modes unless the battery is critical; keeps the LEDs lit while USB is not configured */
extern __xdata uint8_t wireless_lit;
/*
 * Indicator state for the current poll, consumed by wireless_indicator_kb():
 *   WIRELESS_IND_LINK_ON      show channel color (connected, or the lit phase of pairing/connecting blink)
 *   WIRELESS_IND_LINK_BLINK   pairing or connecting
 *   WIRELESS_IND_LOW_BLINK    low-battery blink (triggered by a key press)
 *   WIRELESS_IND_LOW_ON       lit phase of the low-battery blink
 */
#define WIRELESS_IND_LINK_ON 0x01
#define WIRELESS_IND_LINK_BLINK 0x02
#define WIRELESS_IND_LOW_BLINK 0x04
#define WIRELESS_IND_LOW_ON 0x08
extern __xdata uint8_t wireless_indicator;

/* Called from redragon_sh68f90.c */
void wireless_init(void);
void wireless_task(void);
void wireless_key_pressed(void);
bool wireless_process_record(uint16_t keycode, keyrecord_t *record);

/* Defined by the board; called every 10 ms after wireless_indicator is updated. */
void wireless_indicator_kb(void);
/* Defined by the board; configures pins for idle sleep (enter) and restores them afterward, with interrupts
 * disabled. */
void wireless_sleep_kb(bool enter);
/* Defined by a keymap to keep USB enabled in 2.4G and BT modes (also prevents idle sleep). */
bool wireless_usb_at_radio_user(void);
