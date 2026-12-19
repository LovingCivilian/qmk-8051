/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

/* LED matrix and key scan (see keyboards/redragon/common-sh68f90/led_pwm.h). Matrix rows serve as both scan strobes and
 * LED sinks: P6.0-P6.7, P5.0-P5.2, P5.7, P4.0, P4.2, P4.4-P4.6, P7.4, P0.4, P0.3, P0.2. PWM channels drive LED rows 0-5
 * (key rows, top to bottom), one channel per color: rows 0-1 use PWM20-PWM25 (P1.0-P1.5), rows 2-3 use PWM10-PWM15
 * (P2.0-P2.5), row 4 uses PWM03-PWM05 (P3.3-P3.5), and row 5 uses PWM00-PWM02 (P3.0-P3.2). */
#define LED_PWM_COLUMN_PINS(X) X(6, 0) X(6, 1) X(6, 2) X(6, 3) X(6, 4) X(6, 5) X(6, 6) X(6, 7) X(5, 0) X(5, 1) X(5, 2) X(5, 7) X(4, 0) X(4, 2) X(4, 4) X(4, 5) X(4, 6) X(7, 4) X(0, 4) X(0, 3) X(0, 2)
#define LED_PWM_ROWS 6
#define LED_PWM_ROW_CHANNELS {12, 15, 6, 9, 3, 0}
/* Each phase is 1429 counts at SYSCLK/2 (119 us), with 5 counts per step. At full brightness, an LED is on for 4.25% of
 * the 2.5 ms frame, compared to about 4% in the stock firmware (170 us of each 200 us phase in a 4.2 ms frame). Pulses
 * start as late as possible while keeping the last channel inside the phase, leaving maximum time for the handler to
 * drive the strobe. */
#define LED_PWM_CLOCK 1
#define LED_PWM_PERIOD 1429
#define LED_PWM_STEP 5
#define LED_PWM_PULSE_START 0x88

/* LED layout for lighting effects: one column per matrix row, 6 LEDs per column, in a single zone. Indicator LEDs sit
 * at matrix positions without keys (marked LED_FX_SKIP in led_fx_pos.h) and are driven by k761_pro.c. */
#define LED_FX_COLUMNS MATRIX_ROWS
#define LED_FX_ROWS 6
#define LED_FX_SKIP_ENABLE
/* EEPROM layout: LED_FX_SAVE_SIZE bytes of lighting settings (led_fx.h), followed by REDRAGON_KB_SETTINGS bytes for
 * roller mode, time format, and BT channel (k761_pro.c). */
#define REDRAGON_KB_SETTINGS 3
#define EECONFIG_KB_DATA_SIZE 9
/* Enables led_fx_color() in k761_pro.c to override key colors for the battery level display (K761_BATT) and turn off
 * key lighting at low battery. */
#define LED_FX_COLOR_HOOK
/* LEDs are lit when USB is configured and not suspended, or in 2.4G/BT mode (link_mode > 0x01, where 0x01 is
 * LINK_MODE_WIRED in link.h) unless the battery is critical (k761_pro.c). The USB device is stopped in 2.4G/BT mode,
 * and at startup until the switch position is known. Keeping LEDs off during startup prevents them from briefly
 * flashing before the host configures USB. */
#ifndef __ASSEMBLER__
extern __xdata unsigned char link_mode;
extern __xdata unsigned char k761_battery_critical;
#endif
#define LED_PWM_LIT ((usb_configured && !usb_suspended) || (link_mode > 0x01 && !k761_battery_critical))

/* Roller (configured in keyboard.json): one step per detent, covering a full quadrature cycle on P0.6 and P0.7. QMK
 * treats P0.6 (pin_a) leading as clockwise, which matches the stock firmware's Volume Up direction. Waits 10 ms between
 * pressing and releasing an encoder-map keycode. */
#define ENCODER_MAP_KEY_DELAY 10

/* Power down the MCU during USB suspend; keys wake it if the host enabled remote wake-up (see k761_pro.c). */
#define SH68F90_SUSPEND_SLEEP

/* The NKRO report has a 14-byte key bitmap (usages 0x00-0x6F) so that it fits a 16-byte packet of the shared
 * endpoint. The keymap has no keycode above 0x6F. */
#define NKRO_REPORT_BITS 14

/* Disable tap and one-shot keys to save flash. LT() and MT() send only their basic keycode, TT() acts as TG(), OSM()
 * acts as a normal modifier, and OSL() does nothing. MO() still works. */
#define NO_ACTION_TAPPING
#define NO_ACTION_ONESHOT
