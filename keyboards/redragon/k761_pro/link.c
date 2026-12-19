/* SPDX-License-Identifier: GPL-2.0-or-later */

/*
 * UART link to the other chip, which handles the slide switches, battery level, LCD, and 2.4G/BT radio.
 *
 * Uses EUART0 in mode 1 (8N1) on P5.5 (TXD) and P5.6 (RXD) at 24 MHz / (16 * 5 + 12) = 260870 baud, plus two control
 * lines:
 * - P4.1: driven low before each 5A frame and released after the last byte.
 * - P0.5: low for replies to the last frame; high for unsolicited 20-byte frames from the other chip. Matching the
 *   stock firmware, unsolicited frames are read only while a radio link is connected.
 *
 * 5A frame format: [5A, cmd, frame_len, data..., checksum], where checksum = FF - sum(cmd, frame_len, data...). Every
 * 5A frame expects a reply. Commands (timed to match stock firmware): F1 00 (switch positions), A0 00 (battery level),
 * C3 (USB power level), BB (BT name, once at startup), and B6 00 (before USB suspend or idle sleep). Radio commands: B4
 * (connect), B8 (pair), B5 (link state), B9 (host LEDs), and A2 (key reports).
 *
 * LCD frames: [50, cmd, data_len, data..., checksum] (same checksum: FF - sum(cmd, data_len, data...)). They expect no
 * reply and skip the P4.1 handshake. The other chip caches each frame's data and renders its screens from it. link.c
 * sends the battery frame automatically, plus anything queued via link_lcd_set() or link_lcd_screen().
 */

#include <stddef.h>
#include "redragon_sh68f90.h"
#include "link.h"
#include "mcs51_isr.h"
#include "timer.h"
#include "wait.h"

/* P4.1 bit in P4CR */
#define REQUEST_BIT 0x02
/* Bit masks for P0.5 in P0PCR, and for TXD (P5.5) and RXD (P5.6) in P5CR and P5PCR. */
#define P0_5_BIT 0x20
#define TXD_BIT 0x20
#define RXD_BIT 0x40
/* Stock firmware timing: F1 every 420 ms; first byte 1.0-1.2 ms after P4.1 goes low; reply timeout 600 ms after the
 * last byte (30 ms for A0, A2, and B9; 1 s for B5). Because the timer has 1 ms resolution, LINK_WAKE_MS gives a 1-2 ms
 * delay. A 5-byte frame takes ~0.2 ms on the wire. */
#define LINK_POLL_MS 420
#define LINK_WAKE_MS 2
#define LINK_TX_TIMEOUT_MS 10
#define LINK_REPLY_TIMEOUT_MS 600
#define LINK_SHORT_TIMEOUT_MS 30
#define LINK_B5_TIMEOUT_MS 1000
/* Stock firmware sends A0 3 s after any USB power level change (including at startup), then every 10 s. Here, the
 * 10 s interval is measured from send rather than reply. On battery, a reading below LINK_BATTERY_CRITICAL shortens the
 * next A0 delay to 400 ms after the reply (stock only does this at 0%). */
#define LINK_BATTERY_CRITICAL 10
#define LINK_BATTERY_FIRST_MS 3000
#define LINK_BATTERY_MS 10000
#define LINK_BATTERY_CRITICAL_MS 400
/* Stock firmware holds off LCD frames for 400 ms after startup and blocks 5A frames while any LCD frame is pending in
 * that window. After each LCD frame, it waits two 20 ms ticks (20-40 ms) before sending anything else; we wait a flat
 * 40 ms. A2 frames bypass this delay. */
#define LCD_START_MS 400
#define LCD_SPACING_MS 40
/* The stock firmware samples P4.3 (inferred to be USB power) every 20 ms; a new level takes effect after 10 consecutive
 * samples differ from the current one. Because the level starts unknown, the first level takes effect 200 ms after
 * startup. */
#define USB_POWER_POLL_MS 20
#define USB_POWER_SAMPLES 10
/* In 2.4G and BT modes, poll B5 until connected, then wait before sending B9 (matching stock). Unlike stock, keep
 * retrying B9 until it is answered; in BT mode the other chip often does not reply, leaving the lock LEDs out of sync
 * with the host. */
#define LINK_B5_POLL_MS 200
#define LINK_B9_DELAY_MS 600
#define LINK_B9_RETRY_MS 100
/* Exceeding this many consecutive A2 NAKs drops the link state back to connecting and resends B4 (stock 0xB59E). Unlike
 * stock, we also count A2 frames that get neither an ACK nor a NAK so an unresponsive radio cannot starve F1 polling
 * (A2 has higher priority than F1). */
#define NAK_MAX 20
/* Timeout for flushing queued A2 frames before idle sleep; anything still queued is dropped. */
#define FLUSH_MS 500

/* Mode bytes for B4 and B8 (matches stock): wired, 2.4G (channel 0), and BT channels 1-3. link_mode is 0 until the
 * first mode change. */
#define LINK_MODE_WIRED 0x01
#define LINK_MODE(ch) (0x25 + 0x10 * (ch))
/* Link states from B5 replies and unsolicited 5A AC frames (meanings inferred from stock firmware). */
#define LINK_PAIRING 0x11
#define LINK_CONNECTING 0x12
#define LINK_CONNECTED 0x22

#define FRAME_START 0x5A
#define LCD_FRAME_START 0x50
#define CMD_F1 0xF1
#define CMD_A0 0xA0
#define CMD_A2 0xA2
#define CMD_C3 0xC3
#define CMD_B4 0xB4
#define CMD_B5 0xB5
#define CMD_B6 0xB6
#define CMD_B8 0xB8
#define CMD_B9 0xB9
#define CMD_BB 0xBB
#define REQUEST_FRAME 5
/* Single-byte A2 replies: A2 = ACK, 55 = NAK. */
#define A2_REPLY 1
#define REPLY_ACK 0xA2
#define REPLY_NAK 0x55
/* Unsolicited frames: 5A AC updates link state, 5A AA updates host LEDs, and any other 5A frame triggers B9 (matching
 * stock). Non-5A frames carry vendor-app commands and are ignored. */
#define UNSOLICITED_LEN 20
#define UNSOLICITED_STATE 0xAC
#define UNSOLICITED_LEDS 0xAA
/* BT name for the BB command (sent as a length byte followed by the name). Stock firmware sends "BT5.0 Keyboard "
 * (0x7E8A) and allows up to 20 bytes via the vendor app. */
static __code const char bb_name[] = "K761 LCD Pro BT5.0";
#define BB_NAME_LEN (sizeof(bb_name) - 1)
#define BB_FRAME (4 + BB_NAME_LEN + 1)
/* Max send attempts for BB when the other chip does not reply. Stock retries forever, which would stall F1 polling
 * since BB has higher priority. */
#define RETRIES 3
/* Expected reply length for C3, B4, B5, B6, B8, B9, and BB (matches stock). */
#define LINK_REPLY_SHORT 4
#define REPORT_FRAME (3 + LINK_REPORT_MAX + 1)
#define TX_MAX (BB_FRAME > REPORT_FRAME ? BB_FRAME : REPORT_FRAME)
/* Reply byte 3 is AA for A0 and other commands, never for F1 (stock firmware 0x3108). */
#define REPLY_OTHER 0xAA

/* Initial battery percentage before the first A0 reply, matching the stock firmware. BATTERY_USB is the charging-bolt
 * bit in the battery frame. */
#define BATTERY_DEFAULT 99
#define BATTERY_FULL 100
#define BATTERY_USB 0x80

/* Queue capacity for LCD_SCREEN frames so menu events arrive in order without being merged. */
#define SCREEN_QUEUE 16
_Static_assert((SCREEN_QUEUE & (SCREEN_QUEUE - 1)) == 0, "SCREEN_QUEUE: a power of 2");

/* Sentinel lcd_value for an unset frame. 0xFF is outside every frame's valid range; link_resume() skips unset frames
 * rather than sending them (a battery value above 100 would select a full-screen image on the other chip). */
#define LCD_UNSET 0xFF

/* 5-entry A2 send queue (matches stock). Reports wait up to QUEUE_WAIT_MS for a free slot (see report_wait()). If the
 * queue is still full, the latest state is saved and enqueued once a slot frees up; stock firmware does this immediately
 * whenever the queue is full (stock 0x6360). */
#define QUEUE_LEN 5
#define QUEUE_WAIT_MS 100
#define KIND_KEYBOARD 0x01
#define KIND_CONSUMER 0x02
#define KIND_FKEYS 0x04
/* A2 report IDs and layouts: ID 0 is the 8-byte 6-key report. ID 2 is the consumer report (a 16-bit usage followed by a
 * 0 byte). ID 4 is the NKRO report: modifiers, a 13-byte bitmap for usages 0x00-0x67, and a final byte for usages 0x85,
 * 0x87-0x8B, 0x91, and 0x92. */
#define ID_KEYBOARD 0x00
#define ID_CONSUMER 0x02
#define ID_NKRO 0x04
#define KEYBOARD_LEN 9
#define CONSUMER_LEN 4
#ifdef NKRO_ENABLE
_Static_assert(2 + NKRO_REPORT_BITS == LINK_REPORT_MAX, "NKRO_REPORT_BITS: 14, the bitmap of the A2 report with ID 4");
#endif

static __code const uint8_t lcd_bit[LCD_COUNT] = {0x01, 0x02, 0x04, 0x08, 0x10};
static __code const uint8_t lcd_cmd[LCD_COUNT] = {0x02, 0x04, 0x13, 0x15, 0x18};
static __code const uint8_t lcd_len[LCD_COUNT] = {2, 4, 1, 2, 1};
/* STATE_HOLD: after a B4 or B8 reply, wait out the rest of the reply timeout so the other chip has time before the next
 * frame; skipped if already connected (stock 0xD179). */
enum { STATE_IDLE, STATE_WAKE, STATE_SEND, STATE_REPLY, STATE_HOLD };

__xdata uint8_t wireless_link_state;
__xdata uint8_t wireless_link_percent = BATTERY_DEFAULT;
__xdata uint8_t wireless_link_reading;
__xdata uint8_t wireless_link_readings;
/* Never set: the other chip does not send any frame that resets the idle timer. */
__xdata bool    wireless_link_activity;
__xdata uint8_t link_usb_power = LINK_USB_POWER_UNKNOWN;
__xdata uint8_t link_charge    = LINK_CHARGE_UNKNOWN;

static __xdata uint8_t link_mode;
static __xdata uint8_t host_leds;

static __xdata uint8_t          tx_buf[TX_MAX];
static __xdata uint8_t          rx_buf[LINK_RX_MAX];
static __xdata uint8_t          high_buf[UNSOLICITED_LEN];
static volatile __xdata uint8_t tx_busy;
static __xdata uint8_t          state;
static __xdata uint8_t          request; /* command of the 5A frame being sent, or 0 for an LCD frame */
static __xdata uint8_t          reply_len;
static __xdata uint16_t         reply_timeout;
static __xdata uint16_t         poll_time;
static __xdata uint16_t         battery_time;
static __xdata uint16_t         state_time;
static __xdata uint16_t         lcd_time;
static __xdata uint8_t          lcd_sent; /* 1 once the first LCD frame is sent */
static __xdata uint8_t          lcd_pending;
static __xdata uint8_t          lcd_value[LCD_COUNT];
static __xdata uint8_t          screen_queue[SCREEN_QUEUE];
static __xdata uint8_t          screen_head;
static __xdata uint8_t          screen_count;
static __xdata uint16_t         usb_time;
static __xdata uint8_t          usb_samples;
static __xdata uint8_t          usb_notify; /* 1 until the other chip answers C3 */
static __xdata uint8_t          paused;     /* 1 from link_suspend_begin() until link_resume() */
static __xdata uint8_t          b6_pending; /* 1 from link_suspend() until B6 is sent */
static __xdata uint8_t          retries;    /* Failed attempts for the current BB frame */
static __xdata uint8_t          b4_pending;
static __xdata uint8_t          b5_pending;
static __xdata uint8_t          b8_pending;
static __xdata uint8_t          b9_pending;
static __xdata uint8_t          bb_pending;
/* 1 after a mode change until B4 is sent (draining pending A2 frames first) */
static __xdata uint8_t  release_pending;
static __xdata uint8_t  prev_mode; /* link_mode before the last mode or channel change */
static __xdata uint16_t b5_time;
static __xdata uint8_t  b9_timer; /* 1 when B9 is scheduled for b9_time + LINK_B9_DELAY_MS */
static __xdata uint16_t b9_time;
static __xdata uint8_t  nak_count;
static __xdata uint8_t  queue_data[QUEUE_LEN][LINK_REPORT_MAX];
static __xdata uint8_t  queue_size[QUEUE_LEN];
static __xdata uint8_t  queue_head;
static __xdata uint8_t  queue_count;
static __xdata uint8_t  report_pending; /* Bitmask of KIND_ report types waiting for a free queue slot */
static __xdata uint8_t  queue_waiting;  /* 1 while report_wait() is running wireless_link_task() */
static __xdata uint8_t  kb_report[LINK_REPORT_MAX];
#ifdef NKRO_ENABLE
/* F13-F20 state (usages 0x68-0x6F, bit n = F13 + n) and the modifiers in the last 6-key report queued by
 * link_send_nkro(). Report ID 4 has no bits for F13-F20. */
static __xdata uint8_t fkeys;
static __xdata uint8_t fkeys_mods;
#endif
static __xdata uint8_t  kb_len;
static __xdata uint16_t consumer_usage;

/* Keep the ISR's indices in direct RAM, since xdata access is slower and this handler delays the PWM0 handler. */
static __data uint8_t          tx_len;
static __data uint8_t          tx_pos;
static volatile __data uint8_t rx_len;
static volatile __data uint8_t high_len;
static volatile __data uint8_t high_enable; /* 1 while accepting unsolicited frames */

/* Runs at priority 3, above PWM0 (2) and USB (1), matching the stock firmware: a received byte only stays in SBUF until
 * the next byte arrives 38 us later. Each invocation services a single flag to minimize PWM0 latency; if the other flag
 * is also set, the interrupt fires again immediately. */
#pragma save
#pragma nooverlay
MCS51_ISR(link_isr, INT_NO_EUART0) {
    if (RI) {
        RI = 0;
        if (P0_5) {
            if (high_enable && high_len < UNSOLICITED_LEN) {
                high_buf[high_len++] = SBUF;
            }
        } else {
            if (rx_len < LINK_RX_MAX) {
                rx_buf[rx_len++] = SBUF;
            }
        }
    } else if (TI) {
        TI = 0;
        if (++tx_pos < tx_len) {
            SBUF = tx_buf[tx_pos];
        } else {
            P4CR &= ~REQUEST_BIT;
            tx_busy = 0;
        }
    }
    /* With PCON.SSTAT set, SCON bits 7-5 report FE, RXOV, and TXCOL, which must be cleared by software. */
    if (SCON & 0xE0) {
        SCON &= 0x1F;
    }
}
#pragma restore

/* Transmits tx_buf[0] through tx_buf[len - 2] followed by the checksum, and starts a new reply. For a 5A frame,
 * wireless_link_task() must drive P4.1 low beforehand; the ISR releases it after the last byte. */
static void tx_start(uint8_t len) {
    uint8_t i;
    uint8_t sum = 0;

    for (i = 1; i < len - 1; i++) {
        sum += tx_buf[i];
    }
    tx_buf[len - 1] = 0xFF - sum;

    rx_len  = 0;
    tx_len  = len;
    tx_pos  = 0;
    tx_busy = 1;
    SBUF    = tx_buf[0];
}

/* Frame payloads: C3 sends the USB power level; B4 and B8 send the mode byte; BB sends the name length and name; A2
 * sends the report at the head of the queue; F1, A0, B5, B6, and B9 send 0. Stock puts the C2 reply count in B6, which
 * is always 0 here since we never send C2. */
static void send_request(void) {
    __xdata uint8_t *d;
    uint8_t          len = REQUEST_FRAME;
    uint8_t          i;

    tx_buf[0] = FRAME_START;
    tx_buf[1] = request;
    tx_buf[3] = 0;
    if (request == CMD_C3) {
        tx_buf[3] = link_usb_power;
    } else if (request == CMD_B4 || request == CMD_B8) {
        tx_buf[3] = link_mode;
    } else if (request == CMD_BB) {
        tx_buf[3] = BB_NAME_LEN;
        for (i = 0; i < BB_NAME_LEN; i++) {
            tx_buf[4 + i] = bb_name[i];
        }
        len = BB_FRAME;
    } else if (request == CMD_A2) {
        d   = queue_data[queue_head];
        len = queue_size[queue_head];
        for (i = 0; i < len; i++) {
            tx_buf[3 + i] = d[i];
        }
        len += 4;
    }
    tx_buf[2] = len;
    tx_start(len);
}

/* Sends the highest-priority queued LCD frame, using the stock firmware's priority order. */
static void send_lcd(void) {
    uint8_t frame = 0;
    uint8_t len;
    uint8_t i;

    while (!(lcd_pending & lcd_bit[frame])) {
        frame++;
    }
    if (frame == LCD_SCREEN) {
        tx_buf[3]   = screen_queue[screen_head];
        screen_head = (screen_head + 1) & (SCREEN_QUEUE - 1);
        if (--screen_count == 0) {
            lcd_pending &= ~lcd_bit[frame];
        }
    } else {
        tx_buf[3] = lcd_value[frame];
        lcd_pending &= ~lcd_bit[frame];
    }
    len       = lcd_len[frame];
    tx_buf[0] = LCD_FRAME_START;
    tx_buf[1] = lcd_cmd[frame];
    tx_buf[2] = len;
    for (i = 4; i < len + 3; i++) {
        tx_buf[i] = 0;
    }
    request = 0;
    tx_start(len + 4);
}

void link_lcd_set(uint8_t frame, uint8_t value) {
    if (lcd_value[frame] != value) {
        lcd_value[frame] = value;
        lcd_pending |= lcd_bit[frame];
    }
}

bool link_lcd_screen(uint8_t value, uint8_t reserve) {
    if (screen_count + reserve >= SCREEN_QUEUE) {
        return false;
    }
    screen_queue[(screen_head + screen_count) & (SCREEN_QUEUE - 1)] = value;
    screen_count++;
    lcd_pending |= lcd_bit[LCD_SCREEN];
    return true;
}

/* Queues the battery frame even when the data has not changed, matching the stock firmware after each A0 reply and USB
 * power change. The data byte holds the battery percentage, with BATTERY_USB set when on USB power and below 100%. */
static void battery_update(void) {
    lcd_value[LCD_BATTERY] = link_usb_power == 1 && wireless_link_percent < BATTERY_FULL ? wireless_link_percent | BATTERY_USB : wireless_link_percent;
    lcd_pending |= lcd_bit[LCD_BATTERY];
}

/* Enqueue a report of the given kind, or mark it pending if the A2 queue is full. */
static void report_add(uint8_t kind) {
    __xdata uint8_t *d;
    uint8_t          i;

    if (queue_count >= QUEUE_LEN) {
        report_pending |= kind;
        return;
    }
    i = queue_head + queue_count;
    if (i >= QUEUE_LEN) {
        i -= QUEUE_LEN;
    }
    d = queue_data[i];
    if (kind == KIND_KEYBOARD) {
        queue_size[i] = kb_len;
        for (i = 0; i < kb_len; i++) {
            d[i] = kb_report[i];
        }
#ifdef NKRO_ENABLE
    } else if (kind == KIND_FKEYS) {
        uint8_t bits = fkeys;
        uint8_t key  = KC_F13;

        queue_size[i] = KEYBOARD_LEN;
        d[0]          = ID_KEYBOARD;
        d[1]          = fkeys_mods;
        d[2]          = 0;
        for (i = 3; i < KEYBOARD_LEN; key++) {
            if (!bits) {
                d[i++] = 0;
            } else if (bits & 1) {
                d[i++] = key;
            }
            bits >>= 1;
        }
#endif
    } else {
        queue_size[i] = CONSUMER_LEN;
        d[0]          = ID_CONSUMER;
        d[1]          = consumer_usage & 0xFF;
        d[2]          = consumer_usage >> 8;
        d[3]          = 0;
    }
    queue_count++;
    report_pending &= ~kind;
}

static void queue_clear(void) {
    queue_count    = 0;
    report_pending = 0;
}

/* On ACK, pop the head entry and enqueue any reports deferred while the queue was full. */
static void queue_next(void) {
    if (++queue_head >= QUEUE_LEN) {
        queue_head = 0;
    }
    queue_count--;
    if (report_pending & KIND_KEYBOARD) {
        report_add(KIND_KEYBOARD);
    }
#ifdef NKRO_ENABLE
    if (report_pending & KIND_FKEYS) {
        report_add(KIND_FKEYS);
    }
#endif
    if (report_pending & KIND_CONSUMER) {
        report_add(KIND_CONSUMER);
    }
}

/* Runs the link for up to QUEUE_WAIT_MS until the A2 queue has a free slot, so bursts that outpace the other chip's
 * acknowledgments (such as VIA macros) all reach the host. Returns immediately if kind is already pending, so a link
 * that stops acknowledging only delays the keyboard once. Re-entrant calls also return immediately, since
 * wireless_link_task() can switch modes and release all keys. Reads RSTSTAT to restart the watchdog (datasheet 8.8),
 * since the main loop does not run during long macros. */
static void report_wait(uint8_t kind) {
    uint16_t t = timer_read();

    if (queue_waiting || (report_pending & kind)) {
        return;
    }
    queue_waiting = 1;
    while (queue_count >= QUEUE_LEN && timer_elapsed(t) < QUEUE_WAIT_MS) {
        (void)RSTSTAT;
        wireless_link_task();
    }
    queue_waiting = 0;
}

static uint8_t link_keyboard_leds(void) {
    return host_leds;
}

/* Pack QMK's 6-key report into A2 report ID 0 (modifiers, reserved byte, 6 keycodes). */
static void link_send_keyboard(report_keyboard_t *report) {
    uint8_t *s = &report->mods;
    uint8_t  i;

    report_wait(KIND_KEYBOARD);
    kb_report[0] = ID_KEYBOARD;
    for (i = 1; i < KEYBOARD_LEN; i++) {
        kb_report[i] = *s++;
    }
    kb_len = KEYBOARD_LEN;
    report_add(KIND_KEYBOARD);
}

#ifdef NKRO_ENABLE
/* Send QMK's NKRO report as A2 report ID 4 (usage n -> byte n >> 3, bit n & 7), and put F13-F20 (the last byte of QMK's
 * bitmap) in a 6-key report instead. Because the host applies modifiers from both reports, the 6-key report carries the
 * current modifiers and is sent again whenever modifiers change after a 6-key report had modifiers set; otherwise the
 * host would release a held modifier or keep a released one pressed. */
static void link_send_nkro(report_nkro_t *report) {
    uint8_t *s = &report->mods;
    uint8_t  i;

    report_wait(KIND_KEYBOARD);
    kb_report[0] = ID_NKRO;
    for (i = 1; i < LINK_REPORT_MAX - 1; i++) {
        kb_report[i] = *s++;
    }
    kb_report[LINK_REPORT_MAX - 1] = 0;
    kb_len                         = LINK_REPORT_MAX;
    report_add(KIND_KEYBOARD);
    if (*s != fkeys || (fkeys_mods && report->mods != fkeys_mods)) {
        report_wait(KIND_FKEYS);
        fkeys      = *s;
        fkeys_mods = report->mods;
        report_add(KIND_FKEYS);
    }
}
#endif

/* System control reports are dropped; the stock protocol has no A2 report for them. */
static void link_send_extra(report_extra_t *report) {
    if (report->report_id == REPORT_ID_CONSUMER) {
        report_wait(KIND_CONSUMER);
        consumer_usage = report->usage;
        report_add(KIND_CONSUMER);
    }
}

host_driver_t wireless_link_driver = {
    .keyboard_leds = link_keyboard_leds,
    .send_keyboard = link_send_keyboard,
#ifdef NKRO_ENABLE
    .send_nkro = link_send_nkro,
#else
    .send_nkro = NULL,
#endif
    .send_mouse = NULL,
    .send_extra = link_send_extra,
#ifdef RAW_ENABLE
    .send_raw_hid = NULL,
#endif
};

/* Drive P4.1 low and start a 5A frame. In wired or 2.4G mode, A2 and B9 send immediately unless the previous mode was
 * BT; everything else waits LINK_WAKE_MS. The stock firmware skips the wait for A2 only when both the current and
 * previous mode bytes are below 0x31 (0xB718), and never waits for B9 (0x8564). If the mode switches directly from BT
 * to 2.4G (skipping wired), each A2 and B9 frame waits LINK_WAKE_MS until the next mode or channel change. */
static void request_start(uint8_t cmd) {
    request       = cmd;
    reply_len     = cmd == CMD_F1 || cmd == CMD_A0 ? LINK_REPLY_LEN : cmd == CMD_A2 ? A2_REPLY : LINK_REPLY_SHORT;
    reply_timeout = cmd == CMD_A0 || cmd == CMD_A2 || cmd == CMD_B9 ? LINK_SHORT_TIMEOUT_MS : cmd == CMD_B5 ? LINK_B5_TIMEOUT_MS : LINK_REPLY_TIMEOUT_MS;
    state_time    = timer_read();
    P4_1          = 0;
    P4CR |= REQUEST_BIT;
    if ((cmd == CMD_A2 || cmd == CMD_B9) && link_mode < LINK_MODE(1) && prev_mode < LINK_MODE(1)) {
        send_request();
        state = STATE_SEND;
    } else {
        state = STATE_WAKE;
    }
}

/* The baud rate generator counts from SBRT = 0x7FFB to 0x7FFF, plus SFINE = 12 extra system clocks per bit (datasheet
 * 8.5.3). */
void wireless_link_init(void) {
    uint8_t i;

    IEN1 &= ~bES0;
    SCON  = 0x50;
    SBRTH = bSBRTEN | 0x7F;
    SBRTL = 0xFB;
    SFINE = 12;
    TI    = 0;
    RI    = 0;
    PCON |= bSSTAT;
    IPH1 |= bPS0H;
    IPL1 |= bPS0L;
    IEN1 |= bES0;
    for (i = 0; i < LCD_COUNT; i++) {
        lcd_value[i] = LCD_UNSET;
    }
    poll_time    = timer_read();
    lcd_time     = poll_time;
    usb_time     = poll_time;
    battery_time = poll_time - (LINK_BATTERY_MS - LINK_BATTERY_FIRST_MS);
    bb_pending   = 1;
}

/* A channel change sends B4 after the A2 queue drains; pairing sends B8 immediately. */
void wireless_link_connect(uint8_t channel, bool pair) {
    prev_mode           = link_mode;
    link_mode           = LINK_MODE(channel);
    b4_pending          = !pair;
    b8_pending          = pair;
    release_pending     = !pair;
    wireless_link_state = pair ? WIRELESS_LINK_PAIRING : WIRELESS_LINK_CONNECTING;
}

void wireless_link_off(void) {
    prev_mode           = link_mode;
    link_mode           = LINK_MODE_WIRED;
    b4_pending          = 1;
    b8_pending          = 0;
    release_pending     = 1;
    wireless_link_state = WIRELESS_LINK_NONE;
}

/* The stock firmware has no frame that deletes the other chip's bonds. */
void wireless_link_reset_bonds(void) {}

static uint8_t state_of(uint8_t value) {
    return value == LINK_CONNECTED ? WIRELESS_LINK_CONNECTED : value == LINK_CONNECTING ? WIRELESS_LINK_CONNECTING : value == LINK_PAIRING ? WIRELESS_LINK_PAIRING : WIRELESS_LINK_NONE;
}

/* Process a complete unsolicited frame from high_buf (received while P0.5 is high). */
static void unsolicited_frame(void) {
    if (high_buf[0] == FRAME_START) {
        if (high_buf[1] == UNSOLICITED_STATE) {
            wireless_link_state = state_of(high_buf[2]);
        } else if (high_buf[1] == UNSOLICITED_LEDS) {
            host_leds = high_buf[2];
        } else {
            b9_pending = 1;
        }
    }
}

/* Handle an A2 reply: pop the head entry on ACK; keep it for retry on NAK, unexpected byte, or timeout. */
static void a2_reply(uint8_t n) {
    if (n >= A2_REPLY && rx_buf[0] == REPLY_ACK) {
        nak_count = 0;
        if (queue_count) {
            queue_next();
        }
        return;
    }
    if (++nak_count > NAK_MAX) {
        nak_count           = 0;
        wireless_link_state = WIRELESS_LINK_CONNECTING;
        b4_pending          = 1;
    }
}

/* Handle replies to radio and Bluetooth name commands (B4, B5, B8, B9, BB). A reply is valid when byte 1 matches the
 * command and byte 3 is AA. */
static void radio_reply(uint8_t ok) {
    uint8_t s;

    switch (request) {
        case CMD_B4:
            if (ok) {
                b4_pending = 0;
                if (link_mode == LINK_MODE_WIRED) {
                    wireless_link_state = WIRELESS_LINK_NONE;
                    queue_clear();
                } else {
                    wireless_link_state = WIRELESS_LINK_CONNECTING;
                    if (!wireless_usb_at_radio_user()) {
                        wireless_stop_usb();
                    }
                    b5_pending = 1;
                }
            }
            break;
        case CMD_B8:
            if (ok) {
                b8_pending = 0;
                b9_pending = 0;
                b5_pending = 1;
            }
            break;
        /* B5 reply byte 2 is the link state; 0 resends B4 (if connecting) or B8 (if pairing). */
        case CMD_B5:
            if (ok) {
                b5_pending = 0;
                s          = state_of(rx_buf[2]);
                if (s != WIRELESS_LINK_NONE) {
                    wireless_link_state = s;
                    if (s == WIRELESS_LINK_CONNECTED) {
                        b9_timer = 1;
                        b9_time  = timer_read();
                    }
                } else if (rx_buf[2] == 0) {
                    if (wireless_link_state == WIRELESS_LINK_CONNECTING) {
                        b4_pending = 1;
                    } else if (wireless_link_state == WIRELESS_LINK_PAIRING) {
                        b8_pending = 1;
                    }
                }
            }
            break;
        case CMD_B9:
            if (ok) {
                host_leds = rx_buf[2];
            } else if (wireless_link_state == WIRELESS_LINK_CONNECTED) {
                b9_timer = 1;
                b9_time  = timer_read() - (LINK_B9_DELAY_MS - LINK_B9_RETRY_MS);
            }
            break;
        case CMD_BB:
            if (ok || ++retries >= RETRIES) {
                retries    = 0;
                bb_pending = 0;
            }
            break;
    }
    if (ok && (request == CMD_B4 || request == CMD_B8) && wireless_link_state != WIRELESS_LINK_CONNECTED) {
        state = STATE_HOLD;
    }
}

void wireless_link_task(void) {
    uint8_t  n;
    uint8_t  ok;
    uint16_t t;

    if (timer_elapsed(usb_time) >= USB_POWER_POLL_MS) {
        usb_time = timer_read();
        n        = P4_3;
        if (n == link_usb_power) {
            usb_samples = 0;
        } else if (++usb_samples >= USB_POWER_SAMPLES) {
            usb_samples    = 0;
            link_usb_power = n;
            wireless_set_usb_power(n);
            usb_notify   = 1;
            battery_time = timer_read() - (LINK_BATTERY_MS - LINK_BATTERY_FIRST_MS);
            battery_update();
        }
    }

    if (link_mode > LINK_MODE_WIRED && wireless_link_state != WIRELESS_LINK_CONNECTED && timer_elapsed(b5_time) >= LINK_B5_POLL_MS) {
        b5_time    = timer_read();
        b5_pending = 1;
    }
    if (b9_timer && timer_elapsed(b9_time) >= LINK_B9_DELAY_MS) {
        b9_timer   = 0;
        b9_pending = 1;
    }
    /* Reset the unsolicited-frame buffer index whenever P0.5 is low (stock 0xA7BC). */
    n = link_mode > LINK_MODE_WIRED && wireless_link_state == WIRELESS_LINK_CONNECTED;
    if (n != high_enable || !P0_5) {
        high_enable = n;
        high_len    = 0;
    } else if (high_len >= UNSOLICITED_LEN) {
        unsolicited_frame();
        high_len = 0;
    }

    switch (state) {
        case STATE_IDLE:
            /* A2 frames have top priority and bypass the post-LCD delay (stock 0x6360). Send them only while connected,
             * or while draining key releases after a mode change before B4 goes out; otherwise clear the queue. */
            if (queue_count) {
                if (wireless_link_state == WIRELESS_LINK_CONNECTED || release_pending) {
                    request_start(CMD_A2);
                    break;
                }
                queue_clear();
            }
            if (lcd_sent && timer_elapsed(lcd_time) < LCD_SPACING_MS) {
                break;
            }
            /* Suppress all frames except B6 between link_suspend_begin() and link_resume(). Every 5A frame pulls P4.1
             * low, and the stock firmware pulses P4.1 low on wake from USB suspend, presumably to wake the other
             * chip. */
            if (paused) {
                if (b6_pending) {
                    b6_pending = 0;
                    request_start(CMD_B6);
                }
                break;
            }
            /* LCD frames go first, then 5A frames in stock priority order (0xA37F): C3, BB, F1, B4, B8, B5, B9, A0. C3
             * retries until acknowledged; B4 waits for the A2 queue to drain. */
            if (lcd_pending) {
                if (lcd_sent || timer_elapsed(lcd_time) >= LCD_START_MS) {
                    lcd_time   = timer_read();
                    lcd_sent   = 1;
                    state_time = lcd_time;
                    send_lcd();
                    state = STATE_SEND;
                }
            } else if (usb_notify) {
                request_start(CMD_C3);
            } else if (bb_pending) {
                request_start(CMD_BB);
            } else if (timer_elapsed(poll_time) >= LINK_POLL_MS) {
                poll_time = timer_read();
                request_start(CMD_F1);
            } else if (b4_pending) {
                release_pending = 0;
                request_start(CMD_B4);
            } else if (b8_pending) {
                request_start(CMD_B8);
            } else if (b5_pending) {
                request_start(CMD_B5);
            } else if (b9_pending) {
                b9_pending = 0;
                request_start(CMD_B9);
            } else if (timer_elapsed(battery_time) >= LINK_BATTERY_MS) {
                battery_time = timer_read();
                request_start(CMD_A0);
            }
            break;
        case STATE_WAKE:
            if (timer_elapsed(state_time) >= LINK_WAKE_MS) {
                state_time = timer_read();
                send_request();
                state = STATE_SEND;
            }
            break;
        case STATE_SEND:
            if (!tx_busy) {
                state_time = timer_read();
                state      = request ? STATE_REPLY : STATE_IDLE;
            } else if (timer_elapsed(state_time) >= LINK_TX_TIMEOUT_MS) {
                IEN1 &= ~bES0;
                P4CR &= ~REQUEST_BIT;
                tx_busy = 0;
                IEN1 |= bES0;
                state = STATE_IDLE;
            }
            break;
        case STATE_HOLD:
            if (timer_elapsed(state_time) >= reply_timeout) {
                state = STATE_IDLE;
            }
            break;
        case STATE_REPLY:
            n = rx_len;
            t = timer_elapsed(state_time);
            if (n < reply_len && t < reply_timeout) {
                break;
            }
            state = STATE_IDLE;
            ok    = n >= LINK_REPLY_SHORT && rx_buf[0] == FRAME_START && rx_buf[1] == request && rx_buf[3] == REPLY_OTHER;
            if (request == CMD_A2) {
                a2_reply(n);
            } else if (request == CMD_F1) {
                if (n >= LINK_REPLY_LEN && rx_buf[0] == FRAME_START && rx_buf[1] == CMD_F1 && rx_buf[3] != REPLY_OTHER) {
                    link_charge = rx_buf[3];
                    link_switches_received(rx_buf[4]);
                }
            } else if (request == CMD_C3) {
                /* If the USB power level changed after C3 was sent, keep C3 pending so it is resent with the new
                 * level. */
                if (ok && tx_buf[3] == link_usb_power) {
                    usb_notify = 0;
                }
            } else if (request == CMD_A0) {
                if (n >= LINK_REPLY_LEN && ok) {
                    /* Reply byte 2 is the battery percentage (stock firmware 0x3336). A value above 100 would
                     * select a full-screen image on the other chip. */
                    wireless_link_percent = rx_buf[2] > BATTERY_FULL ? BATTERY_FULL : rx_buf[2];
                    wireless_link_reading = wireless_link_percent;
                    wireless_link_readings++;
                    battery_update();
                    if (wireless_link_reading < LINK_BATTERY_CRITICAL && link_usb_power == 0) {
                        battery_time = timer_read() - (LINK_BATTERY_MS - LINK_BATTERY_CRITICAL_MS);
                    }
                }
            } else if (request != CMD_B6) {
                radio_reply(ok);
            }
            break;
    }
}

/* Both functions read RSTSTAT to reset the watchdog, since finishing an in-flight exchange plus the B6 exchange can
 * exceed the 1024 ms watchdog period. */
void link_suspend_begin(void) {
    uint16_t start = timer_read();

    /* Drain queued A2 frames (key releases before idle sleep) first, for up to FLUSH_MS. */
    while (queue_count && timer_elapsed(start) < FLUSH_MS) {
        (void)RSTSTAT;
        wireless_link_task();
    }
    queue_clear();
    paused = 1;
    while (state != STATE_IDLE) {
        (void)RSTSTAT;
        wireless_link_task();
    }
}

void link_suspend(void) {
    paused     = 1;
    b6_pending = 1;
    while (b6_pending || state != STATE_IDLE) {
        (void)RSTSTAT;
        wireless_link_task();
    }
}

/* Matches the stock firmware (0xEC7C), except stock also disables the entire EUART (0xED9B). Here we only disable
 * reception so SCON stays in mode 1 for link_wake(). */
void link_sleep(void) {
    REN = 0;
    P0PCR &= ~P0_5_BIT;
    P4PCR &= ~REQUEST_BIT;
    P5CR &= ~TXD_BIT;
    P5PCR &= ~RXD_BIT;
}

void link_wake(void) {
    P5PCR |= RXD_BIT;
    P5CR |= TXD_BIT;
    P4PCR |= REQUEST_BIT;
    P0PCR |= P0_5_BIT;
    REN = 1;
}

/* Stock firmware pulses P4.1 for 10 NOPs at 24 MHz (~0.5 us, 0x71DC). In 2.4G and BT modes, follow up with B5, matching
 * stock idle-sleep wake (0x6F9C). */
void link_resume(void) {
    uint8_t i;

    P4_1 = 0;
    P4CR |= REQUEST_BIT;
    wait_us(1);
    P4CR &= ~REQUEST_BIT;
    lcd_sent     = 0;
    lcd_time     = timer_read();
    poll_time    = lcd_time;
    battery_time = lcd_time - (LINK_BATTERY_MS - LINK_BATTERY_FIRST_MS);
    paused       = 0;
    if (link_mode > LINK_MODE_WIRED) {
        b5_pending = 1;
    }
    for (i = 0; i < LCD_COUNT; i++) {
        if (i != LCD_SCREEN && lcd_value[i] != LCD_UNSET) {
            lcd_pending |= lcd_bit[i];
        }
    }
}
