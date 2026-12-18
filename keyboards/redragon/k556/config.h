/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

/* Sleep the MCU during USB suspend; key presses wake it (led_dma.c). */
#define CH555_SUSPEND_SLEEP

/* On the K556, the red and green LED outputs are swapped on the PCB. Stock V0101 compensates by swapping those
 * bytes when copying its LED buffer to the controller's buffer (@0x9828). */
#define LED_DMA_SWAP_RED_GREEN

/* Lock indicators above the numpad are single-color LEDs in group 7 of LED matrix COMs 8 and 9, driven by
 * redragon_ch555.c. These offsets match the bytes stock V0101 writes after its buffer copy (@0xdd37, @0x9828). The
 * K556 has no Win Lock LED, and stock firmware does not write a Win Lock state. */
#define LED_NUM_LOCK_BYTE LED_DMA_BYTE(8, 7, 1)
#define LED_CAPS_LOCK_BYTE LED_DMA_BYTE(9, 7, 1)
#define LED_SCROLL_LOCK_BYTE LED_DMA_BYTE(9, 7, 3)

/* Lighting effect grid: one column per matrix column (COM), with 8 LEDs (groups) per column. */
#define LED_FX_COLUMNS MATRIX_COLS
#define LED_FX_ROWS 8
/* Lighting effects (led_fx.h) cover key LEDs as one zone; indicators are skipped (LED_FX_SKIP in led_fx_pos.h). */
#define LED_FX_SKIP_ENABLE
/* The numpad (except 1), Page Up, and Page Down are not wired on the matrix row matching their physical row, so row
 * modes look up the key row in led_row[] (led_fx_pos.h). */
#define LED_FX_KEY_ROWS
