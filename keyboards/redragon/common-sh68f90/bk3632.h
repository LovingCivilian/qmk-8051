/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "sh68f90a.h"
#include "wireless.h"

/*
 * Beken BK3632 radio link driver (implements the wireless.h interface).
 *
 * Define the Bluetooth names in the board's config.h (up to 27 bytes each):
 *   BK3632_NAME_BT5       BT 5.0 (BLE) name
 *   BK3632_NAME_BT3       BT 3.0 name
 *
 * Diagnostic options for a keymap's config.h:
 *   BK3632_STATS_ENABLE   link counters in bk3632_stats
 *   BK3632_BATTERY_MOCK   enables bk3632_mock_percent()
 */

/* Longest frame from the radio that is kept; the stock firmware keeps 23 bytes. */
#define BK3632_RX_MAX 32

#ifdef BK3632_STATS_ENABLE
/* Link counters, each wrapping at 256, for a keymap's readout */
typedef struct {
    uint8_t sent;        /* frames to the radio */
    uint8_t received;    /* frames from the radio */
    uint8_t bad;         /* replies (type 2) and frames of type 8 with a wrong checksum or length */
    uint8_t timeouts;    /* TX frames whose last byte was not sent within TX_TIMEOUT_MS */
    uint8_t uart_errors; /* FE, RXOV and TXCOL as they have occurred, ORed (SCON bits 7-5) */
    uint8_t last_cmd;    /* the command of the last frame to the radio */
} bk3632_stats_t;

extern __xdata bk3632_stats_t bk3632_stats;
#endif
/* The last frame from the radio, and its length */
extern __xdata uint8_t bk3632_frame[BK3632_RX_MAX];
extern __xdata uint8_t bk3632_frame_len;
/* Bytes from the radio of a frame that has not ended yet */
extern volatile __data uint8_t bk3632_rx_len;
/* Host LED state from the last status reply in radio mode */
extern __xdata uint8_t bk3632_host_leds;
/* Battery value from the last status reply in radio mode (measured by the radio) */
extern __xdata uint16_t bk3632_battery;

/* Sends the status request, if the link is free and the BT names have been sent. */
bool bk3632_request_status(void);
#ifdef BK3632_BATTERY_MOCK
/* Mock battery percentage that overrides the real reading (even on USB power) and sets the corresponding battery value;
 * WIRELESS_NO_PERCENT disables the mock. */
void bk3632_mock_percent(uint8_t percent);
#endif

/* Declared here so that main.c, which includes this (MCS51_ISR_HEADERS in rules.mk), puts it in the interrupt vector
 * table. */
void bk3632_isr(void) __interrupt(INT_NO_EUART0);
