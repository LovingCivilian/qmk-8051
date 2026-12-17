/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

/* LED matrix and key scan (see keyboards/redragon/common-sh68f90/led_pwm.h). Matrix rows serve as strobes: P6.0-P6.7,
 * P5.0-P5.2, P5.7, P4.0, P4.2, P4.3, P4.5, P4.6, P7.4, P0.5-P0.7. PWM channels drive LED rows 0-5 (key rows, top to
 * bottom), one channel per color: rows 0-1 on PWM20-PWM25 (P1.0-P1.5), rows 2-3 on PWM10-PWM15 (P2.0-P2.5), row 4 on
 * PWM03-PWM05 (P3.3-P3.5), and row 5 on PWM00-PWM02 (P3.0-P3.2). */
#define LED_PWM_COLUMN_PINS(X) X(6, 0) X(6, 1) X(6, 2) X(6, 3) X(6, 4) X(6, 5) X(6, 6) X(6, 7) X(5, 0) X(5, 1) X(5, 2) X(5, 7) X(4, 0) X(4, 2) X(4, 3) X(4, 5) X(4, 6) X(7, 4) X(0, 5) X(0, 6) X(0, 7)
#define LED_PWM_ROWS 6
#define LED_PWM_ROW_CHANNELS {12, 15, 6, 9, 3, 0}
/* Each phase is 1429 counts at SYSCLK/2 (119 us), with 5 counts per step. At full value, an LED is lit for 4.25% of the
 * 2.5 ms frame, matching the stock firmware's duty cycle (1143 counts per phase, 4 counts per step). Pulses start as
 * late as possible while keeping the last channel's pulse within the phase, giving the handler the most time to drive
 * the strobe beforehand. */
#define LED_PWM_CLOCK 1
#define LED_PWM_PERIOD 1429
#define LED_PWM_STEP 5
#define LED_PWM_PULSE_START 0x88

/* LED layout for lighting effects: single zone, one column per matrix row, 6 LEDs per column. Indicator LEDs sit at
 * keyless matrix positions (marked LED_FX_SKIP in led_fx_pos.h) and are driven by k689_pro.c. */
#define LED_FX_COLUMNS MATRIX_ROWS
#define LED_FX_ROWS 6
#define LED_FX_SKIP_ENABLE
/* Lighting settings are stored in the keyboard's EEPROM data block (LED_FX_SAVE_SIZE bytes; see led_fx.h). */
#define EECONFIG_KB_DATA_SIZE 6

/* Enable RD_ATAB (Fn+F3) and RD_VCMD (MAC base layer F4); see redragon_sh68f90.h. */
#define REDRAGON_ALT_TAB_KEY
#define REDRAGON_VOICE_KEY

/* Power down the MCU during USB suspend; key presses wake it if the host enabled remote wake-up (see k689_pro.c). */
#define SH68F90_SUSPEND_SLEEP

/* The NKRO report has a 14-byte key bitmap (usages 0x00-0x6F) so that it fits a 16-byte packet of the shared
 * endpoint. The keymap has no keycode above 0x6F. */
#define NKRO_REPORT_BITS 14
