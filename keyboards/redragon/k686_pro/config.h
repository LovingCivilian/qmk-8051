/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

/* LED matrix and key scan (keyboards/redragon/common-sh68f90/led_pwm.h). The strobes are the matrix rows: P6.0-P6.7,
 * P5.0-P5.2, P5.7, P4.0, P4.2, P4.3, P4.5, P4.6, P7.4, P0.5. The PWM channels are the LED rows 0-5 (the key rows, top
 * row 0), with one channel per color: rows 0 and 1 PWM20-PWM25 (P1.0-P1.5), rows 2 and 3 PWM10-PWM15 (P2.0-P2.5),
 * row 4 PWM03-PWM05 (P3.3-P3.5), row 5 PWM00-PWM02 (P3.0-P3.2). */
#define LED_PWM_COLUMN_PINS(X) X(6, 0) X(6, 1) X(6, 2) X(6, 3) X(6, 4) X(6, 5) X(6, 6) X(6, 7) X(5, 0) X(5, 1) X(5, 2) X(5, 7) X(4, 0) X(4, 2) X(4, 3) X(4, 5) X(4, 6) X(7, 4) X(0, 5)
#define LED_PWM_ROWS 6
#define LED_PWM_ROW_CHANNELS {12, 15, 6, 9, 3, 0}
/* Phases of 1500 counts at SYSCLK/2, 125 us, with pulses of 5 counts per step, and 20 phases, the last without a
 * strobe, as in the stock firmware: an LED at full value is lit for 4.25 % of the 2.5 ms frame, the stock firmware's
 * share. The pulses start at the latest count at which the last channel's pulse still ends within the phase, so that
 * the handler has the most time to drive the strobe of the phase before they start. */
#define LED_PWM_CLOCK 1
#define LED_PWM_PERIOD 1500
#define LED_PWM_STEP 5
#define LED_PWM_PULSE_START 0xCF
#define LED_PWM_PHASES 20

/* LED layout for lighting effects: one column per matrix row, 6 LEDs per column, in a single zone. Indicator LEDs sit
 * at matrix positions without keys (LED_FX_SKIP in led_fx_pos.h) and are driven by k686_pro.c. */
#define LED_FX_COLUMNS MATRIX_ROWS
#define LED_FX_ROWS 6
#define LED_FX_SKIP_ENABLE
/* EEPROM data block layout: lighting settings (LED_FX_SAVE_SIZE bytes; see led_fx.h), BT channel (wireless.h), and knob
 * mode (REDRAGON_KB_SETTINGS bytes; see k686_pro.c). */
#define REDRAGON_KB_SETTINGS 1
#define EECONFIG_KB_DATA_SIZE 8

/* Wireless module (wireless.h): the 3-position switch connects P0.7 (2.4G) or P0.6 (BT) to GND, P4.4 is high on USB
 * power, and P7.7 is low while charging. In led_fx_color(), it overrides key colors to show battery level and turns off
 * key lighting when the battery is low. */
#define REDRAGON_WIRELESS
#define WIRELESS_MODE_24G_PIN PORT0_7
#define WIRELESS_MODE_BT_PIN PORT0_6
#define WIRELESS_USB_POWER_PIN PORT4_4
#define WIRELESS_CHARGE_PIN PORT7_7
#define LED_FX_COLOR_HOOK
#define BK3632_NAME_BT5 "K686 Eisa Pro BT5.0"
#define BK3632_NAME_BT3 "K686 Eisa Pro BT3.0"
/* Keep LEDs lit while USB is configured and not suspended, or in 2.4G/BT mode (where USB is stopped) unless the battery
 * is critical (wireless_lit). */
#ifndef __ASSEMBLER__
extern __xdata unsigned char wireless_lit;
#endif
#define LED_PWM_LIT ((usb_configured && !usb_suspended) || wireless_lit)

/* Enable RD_ATAB (Fn+F3) and RD_VCMD (MAC base layer F4); see redragon_sh68f90.h. */
#define REDRAGON_ALT_TAB_KEY
#define REDRAGON_VOICE_KEY

/* Knob (encoder in keyboard.json): one step per detent, which is 4 transitions of P0.3 and P4.1. QMK counts a step
 * that P0.3 (pin_a) starts as clockwise, and the stock firmware sends Volume Up for it. 10 ms between the press and the
 * release of its keycode (encoder map). */
#define ENCODER_MAP_KEY_DELAY 10

/* During USB suspend, the MCU idles at 128 kHz and wakes every 10 ms to read the 3-position switch, since the BT
 * position cannot wake it from power-down. Key presses wake it if the host enabled remote wake-up (k686_pro.c). */
#define SH68F90_SUSPEND_SLEEP
#define SH68F90_SUSPEND_POLL_MS 10

/* The NKRO report has a 14-byte key bitmap (usages 0x00-0x6F) so that it fits a 16-byte packet of the shared
 * endpoint. The keymap has no keycode above 0x6F. */
#define NKRO_REPORT_BITS 14

/* Disable tap and one-shot keys to save flash. LT() and MT() send only their basic keycode, TT() acts as TG(), OSM()
 * acts as a normal modifier, and OSL() does nothing. MO() still works. */
#define NO_ACTION_TAPPING
#define NO_ACTION_ONESHOT
