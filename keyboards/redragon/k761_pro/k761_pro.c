/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "k761_pro.h"
#include "led_pwm.h"
#include "link.h"
#include "usb_device.h"

/* Saved in EEPROM alongside lighting settings:
 *   [0] roller mode (0 = volume, 1 = key LED brightness)
 *   [1] last time format set under QMK (0 = 24h, 1 = 12h; the other chip stores its own copy in flash) */
__xdata uint8_t redragon_kb_settings[REDRAGON_KB_SETTINGS];
#define roller_light redragon_kb_settings[0]
#define time_format redragon_kb_settings[1]

/* Ensure the LED driver never drives pins used by the other chip, roller, USB power, or LED supply: P0.5-P0.7, P4.1,
 * P4.3, P4.7, P5.5, P5.6, and P7.5-P7.7. */
#define NOT_RESERVED(p, b) &&!(((p) == 0 && (b) >= 5) || ((p) == 4 && ((b) == 1 || (b) == 3 || (b) == 7)) || ((p) == 5 && ((b) == 5 || (b) == 6)) || ((p) == 7 && (b) >= 5))
_Static_assert(LED_PWM_ROWS == 6 && (1 LED_PWM_COLUMN_PINS(NOT_RESERVED)), "LED_PWM_ROWS: 6; LED_PWM_COLUMN_PINS: not P0.5-P0.7, P4.1, P4.3, P4.7, P5.5, P5.6, or P7.5-P7.7");

/*
 * Configure all pins to match the stock firmware's direction, pull-up, and initial level (output levels are written
 * before directions):
 * - Key matrix: rows (shared with LED columns) are outputs driven high; the six key inputs are inputs with pull-ups.
 * - LEDs: channels on P1-P3 are outputs driven low.
 * - Other chip (link.c): TXD (P5.5) is an output driven high until the EUART sends its first byte; RXD (P5.6), request
 *   line P4.1, and P0.5 are inputs with pull-ups. P4.1 has its data bit at 0, so link.c drives it low by making it an
 *   output.
 * - Roller: P0.6 and P0.7 are inputs with pull-ups.
 * - USB: P0.0 and P0.1 are the USB pins; P4.3 (USB power, inferred) is an input without a pull-up.
 * - Other outputs: P4.7 and P7.5 driven high; P7.6 and P7.7 driven low.
 */
static void port_init(void) {
    P0    = 0x1C;
    P0PCR = 0xFC;
    P0CR  = 0x1C;
    P1    = 0x00;
    P1PCR = 0x00;
    P1CR  = 0x3F;
    P2    = 0x00;
    P2PCR = 0x00;
    P2CR  = 0x3F;
    P3    = 0x00;
    P3PCR = 0x02;
    P3CR  = 0x3F;
    P4    = 0xF5;
    P4PCR = 0xF7;
    P4CR  = 0xF5;
    P5    = 0xA7;
    P5PCR = 0xDF;
    P5CR  = 0xA7;
    P6    = 0xFF;
    P6PCR = 0xFF;
    P6CR  = 0xFF;
    P7    = 0x30;
    P7PCR = 0xFF;
    P7CR  = 0xF0;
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

/* Skip the stock startup animation and go straight to the home screen. The other chip triggers that animation on the
 * stock firmware's first LCD frame (50 08 01 00), so we never send it or the connection splash (50 17). Until the
 * switches are read, report wired WIN mode to match the default layer. */
void keyboard_post_init_kb(void) {
    redragon_init();
    link_lcd_set(LCD_STATUS, LCD_STATUS_WIRED);
    link_lcd_screen(LCD_SCREEN_HOME, 0);
    keyboard_post_init_user();
}

/*
 * Date and time setup using the other chip's LCD menus. Holding the roller button for SETUP_HOLD_MS opens the
 * time-format screen with the saved format; each roller step toggles between 12H and 24H. Pressing the button advances
 * to the time-set screen, where roller steps adjust the current field and presses move to the next. Pressing on the
 * last field updates the clock and returns to the home screen. After SETUP_TIMEOUT_MS with no roller input, QMK exits
 * setup by sending the home screen frame without updating the clock. While setup is active, the roller sends nothing to
 * the host.
 *
 * The other chip saves the time format on every format frame and cannot report its current setting. QMK saves its own
 * copy when leaving the format screen so the next session starts with the other chip's current format.
 */
#define SETUP_HOLD_MS 2000
#define SETUP_TIMEOUT_MS 30000
#define SETUP_FIELDS 6
/* Queue slots reserved for button presses and the home screen frame when queuing a roller step. */
#define SETUP_STEP_RESERVE 4
enum { SETUP_OFF, SETUP_FORMAT, SETUP_TIME };
static __xdata uint8_t  setup_state;
static __xdata uint8_t  setup_field;
static __xdata uint8_t  setup_format; /* time_format when setup opened */
static __xdata uint8_t  roller_held;  /* roller button held outside setup; cleared on release or when setup opens */
static __xdata uint16_t setup_time;   /* timestamp of roller press outside setup, or last roller input during setup */

static void setup_format_end(void) {
    if (time_format != setup_format) {
        redragon_save_settings();
    }
}

static void setup_end(void) {
    if (setup_state == SETUP_FORMAT) {
        setup_format_end();
    }
    link_lcd_screen(LCD_SCREEN_HOME, 0);
    setup_state = SETUP_OFF;
}

static void setup_press(void) {
    setup_time = timer_read();
    if (setup_state == SETUP_FORMAT) {
        setup_format_end();
        setup_state = SETUP_TIME;
        setup_field = 0;
        link_lcd_screen(LCD_SCREEN_TIME_OPEN, 0);
    } else if (++setup_field < SETUP_FIELDS) {
        link_lcd_screen(LCD_SCREEN_TIME_NEXT, 0);
    } else {
        link_lcd_screen(LCD_SCREEN_TIME_SAVE, 0);
        setup_end();
    }
}

/* Only update time_format when its frame is actually queued, so it stays in sync with the screen. */
static void setup_step(uint16_t keycode) {
    setup_time = timer_read();
    if (setup_state == SETUP_FORMAT) {
        if (link_lcd_screen(time_format ? LCD_SCREEN_FORMAT_24H : LCD_SCREEN_FORMAT_12H, SETUP_STEP_RESERVE)) {
            time_format = !time_format;
        }
    } else {
        link_lcd_screen(keycode == K761_PRO_RLUP ? LCD_SCREEN_TIME_UP : LCD_SCREEN_TIME_DOWN, SETUP_STEP_RESERVE);
    }
}

static void setup_task(void) {
    if (roller_held && timer_elapsed(setup_time) >= SETUP_HOLD_MS) {
        roller_held  = 0;
        setup_state  = SETUP_FORMAT;
        setup_format = time_format;
        setup_time   = timer_read();
        link_lcd_screen(time_format ? LCD_SCREEN_FORMAT_12H : LCD_SCREEN_FORMAT_24H, 0);
    } else if (setup_state != SETUP_OFF && timer_elapsed(setup_time) >= SETUP_TIMEOUT_MS) {
        setup_end();
    }
}

/* On release, roller step keycodes always unregister volume regardless of mode, so switching modes or entering setup
 * while a key is held cannot leave a key stuck on the host. */
bool process_record_kb(uint16_t keycode, keyrecord_t *record) {
    if (!process_record_user(keycode, record) || !redragon_process_record(keycode, record)) {
        return false;
    }
    switch (keycode) {
        case K761_PRO_RLMD:
            if (record->event.pressed) {
                roller_light = !roller_light;
                redragon_save_settings();
            }
            return false;
        case K761_PRO_RLDN:
        case K761_PRO_RLUP:
            if (!record->event.pressed) {
                unregister_code(keycode == K761_PRO_RLDN ? KC_VOLD : KC_VOLU);
            } else if (setup_state != SETUP_OFF) {
                setup_step(keycode);
            } else if (roller_light) {
                led_fx_adjust(LED_FX_VAL, keycode == K761_PRO_RLDN);
                redragon_save_settings();
            } else {
                register_code(keycode == K761_PRO_RLDN ? KC_VOLD : KC_VOLU);
            }
            return false;
        /* A short press triggers on release, matching the stock firmware. Releasing the hold that opened setup is
         * ignored, and presses during setup trigger immediately. */
        case K761_PRO_RLPR:
            if (setup_state != SETUP_OFF) {
                if (record->event.pressed) {
                    setup_press();
                }
            } else if (record->event.pressed) {
                roller_held = 1;
                setup_time  = timer_read();
            } else if (roller_held) {
                roller_held = 0;
                if (roller_light) {
                    led_fx_adjust(LED_FX_ON, false);
                    redragon_save_settings();
                } else {
                    tap_code(KC_MUTE);
                }
            }
            return false;
    }
    return true;
}

/* Process slide switches from F1 reply byte 4 (called by link.c). Matching stock firmware, a new position takes effect
 * after two consecutive identical replies. Bits 5:4 are 11 = OFF (wired), 10 = 2.4G, 01 = BT; stock decodes bit 4 == 0
 * as 2.4G (0x2E7B). The default layer is 0 for WIN and 2 for MAC (layers 2-3 hold the stock MAC keymaps). Entering MAC
 * mode clears and saves Win Lock (matching GU_TOGG and K686 Pro), whereas stock leaves it enabled and ignores it in MAC
 * mode. */
#define SWITCH_REPLIES 2
static __xdata uint8_t win_replies;
static __xdata uint8_t mac_replies;
static __xdata uint8_t mac_state = 0xFF;
static __xdata uint8_t mode_next = WIRELESS_UNKNOWN;
static __xdata uint8_t mode_replies;

void link_switches_received(uint8_t switches) {
    uint8_t mac  = (switches & LINK_SW_MAC) ? 1 : 0;
    uint8_t mode = (switches & LINK_SW_MODE) == LINK_SW_MODE ? WIRELESS_OFF : !(switches & LINK_SW_BT) ? WIRELESS_24G : WIRELESS_BT;

    if (mode != mode_next) {
        mode_next    = mode;
        mode_replies = 1;
    } else if (mode_replies < SWITCH_REPLIES && ++mode_replies == SWITCH_REPLIES) {
        wireless_set_mode(mode);
    }
    if (mac) {
        win_replies = 0;
        if (mac_replies < SWITCH_REPLIES) {
            mac_replies++;
        }
    } else {
        mac_replies = 0;
        if (win_replies < SWITCH_REPLIES) {
            win_replies++;
        }
    }
    if ((mac ? mac_replies : win_replies) < SWITCH_REPLIES || mac == mac_state) {
        return;
    }
    mac_state = mac;
    default_layer_set((layer_state_t)1 << (mac ? 2 : 0));
    if (mac && keymap_config.no_gui) {
        keymap_config.no_gui = false;
        eeconfig_update_keymap(&keymap_config);
    }
}

#define INDICATOR_VAL 208

/* Lock LED at matrix (14, 3), matching stock: Num Lock = blue (PWM15), Caps Lock = green (PWM14), Scroll Lock = red
 * (PWM13). Win Lock has no dedicated indicator; LWin follows the active lighting effect like other keys. */
#define LOCK_LED_SLOT (14 * LED_FX_ROWS + 3)

bool led_update_kb(led_t led_state) {
    bool res = led_update_user(led_state);

    if (res) {
        led_fx_set_color(LOCK_LED_SLOT, led_state.scroll_lock ? INDICATOR_VAL : 0, led_state.caps_lock ? INDICATOR_VAL : 0, led_state.num_lock ? INDICATOR_VAL : 0);
    }
    return res;
}

/*
 * M LED at matrix (16, 3) (stock 0x06FB). Color bitmask: 1 = red, 2 = green, 4 = blue, each driven at INDICATOR_VAL.
 * - On USB power (all modes): red while charging, green when full (F1 reply byte 3, bit 0).
 * - In 2.4G/BT modes: blinks the channel color (2.4G = R+G, BT1 = B, BT2 = G+B, BT3 = R+B) while pairing or connecting,
 *   overriding the charge colors. Once connected, it stays steady on battery (except during the low-battery blink) and
 *   shows the charge colors on USB power.
 */
#define M_LED_SLOT (16 * LED_FX_ROWS + 3)
#define RED 1
#define GREEN 2
static __code const uint8_t channel_colors[4] = {3, 4, 6, 5};
static __xdata uint8_t      m_led;

void wireless_indicator_kb(void) {
    uint8_t f = wireless_indicator;
    uint8_t c = f & WIRELESS_IND_LINK_ON ? channel_colors[wireless_mode == WIRELESS_BT ? wireless_bt_channel : 0] : 0;

    if (!(f & WIRELESS_IND_LINK_BLINK)) {
        if (wireless_usb_power) {
            c = link_charge == LINK_CHARGE_UNKNOWN ? m_led : (link_charge & 1) ? GREEN : RED;
        } else if (f & WIRELESS_IND_LOW_BLINK) {
            c = f & WIRELESS_IND_LOW_ON ? RED : 0;
        }
    }
    if (c != m_led) {
        m_led = c;
        led_fx_set_color(M_LED_SLOT, c & 1 ? INDICATOR_VAL : 0, c & 2 ? INDICATOR_VAL : 0, c & 4 ? INDICATOR_VAL : 0);
    }
}

/* Idle sleep matching the stock sequence (0x6D0C), without the 1 s LED fade or F0 frames. Run the USB suspend sequence
 * (P7.5 low, drain key releases, P4.7 low, B6), then disable LEDs and key scan (all strobes low), configure link pins
 * for suspend, remove roller input pull-ups, drive USB pins low, and enter power-down with the PLL and USB regulator
 * (REGCON) off. INT4 wakes the MCU on either edge of key inputs or P4.3 (USB power), matching stock; the roller does
 * not wake it. On wake, restart the link via link_resume(). */
#define IT4_BOTH 0xC0
#define INT43 0x08
#define ROLLER_PULLUPS 0xC0
#define USB_PINS 0x03

void wireless_idle_sleep_kb(void) {
    uint8_t ien0, ien1, p0pcr, regcon, usb;

    usb = link_usb_power;
    clear_keyboard();
    gpio_write_pin_low(PORT7_5);
    link_suspend_begin();
    gpio_write_pin_low(PORT4_7);
    link_suspend();
    EA   = 0;
    ien0 = IEN0;
    ien1 = IEN1;
    IEN0 = 0;
    IEN1 = 0;
    led_pwm_sleep(true);
    EX4 = 0;
    EXF0 |= IT4_BOTH;
    IENC |= INT43;
    EXF1 = 0;
    EX4  = 1;
    link_sleep();
    p0pcr = P0PCR;
    P0PCR = p0pcr & (uint8_t)~ROLLER_PULLUPS;
    P0 &= (uint8_t)~USB_PINS;
    P0CR |= USB_PINS;
    regcon = REGCON;
    mcs51_clock_stop();
    REGCON = 0;
    (void)RSTSTAT;
    /* INT4 misses any P4.3 transition that happened before it was enabled. */
    if (P4_3 == usb) {
        MCS51_POWER_DOWN();
        EA = 0;
    }
    REGCON = regcon;
    mcs51_clock_restart();
    (void)RSTSTAT;
    P0CR &= (uint8_t)~USB_PINS;
    P0PCR = p0pcr;
    link_wake();
    led_pwm_wake();
    gpio_write_pin_high(PORT7_5);
    gpio_write_pin_high(PORT4_7);
    IEN1 = ien1;
    IEN0 = ien0;
    EA   = 1;
    link_resume();
    if (setup_state != SETUP_OFF) {
        setup_end();
    } else {
        link_lcd_screen(LCD_SCREEN_HOME, 0);
    }
}

/* Build the LCD status byte (stock 0x006E); see link.h. */
static void status_task(void) {
    uint8_t v = LCD_STATUS_WIRED;

    if (wireless_mode == WIRELESS_24G || wireless_mode == WIRELESS_BT) {
        v = LCD_STATUS_RADIO | LCD_STATUS_LINK(wireless_link_state);
        if (wireless_mode == WIRELESS_BT) {
            v |= LCD_STATUS_BT(wireless_bt_channel);
        }
    }
    if (mac_state == 1) {
        v |= LCD_STATUS_MAC;
    }
    link_lcd_set(LCD_STATUS, v);
}

void housekeeping_task_kb(void) {
    redragon_task();
    setup_task();
    /* MAC mode clears Win Lock in link_switches_received(), so the Win Lock bit is set only in WIN mode, matching the
     * stock firmware. */
    link_lcd_set(LCD_LOCKS, (host_keyboard_leds() & 0x07) | (keymap_config.no_gui ? LCD_LOCKS_WIN_LOCK : 0));
    link_lcd_set(LCD_ROLLER, roller_light ? LCD_ROLLER_LIGHT : LCD_ROLLER_VOLUME);
    status_task();
}

/*
 * Matches the stock USB suspend sequence, without F0 frames (their purpose is unknown, and they made no difference on a
 * USB meter that does not read much below 20 mA). Drives P7.5 low, calls link_suspend_begin(), drives P4.7 low, and
 * calls link_suspend() to send B6. On bus resume, drives both pins high and restarts the link.
 *
 * If suspend fires before two F1 replies have determined the mode, stop the USB device instead of powering down so the
 * MCU can finish reading the switches; wireless_set_mode() restarts USB in wired mode. (The USB controller signals
 * suspend on an idle bus between attach and the first bus reset, or when powered by battery or a charger with no host.)
 *
 * Also skip this sequence if suspend fires before USB configuration while P4.3 shows USB power: sending B6 then blanks
 * the LCD at plug-in (stock only suspends after 5 s without SOF). Booting on battery with no cable still runs the
 * sequence and sends B6.
 */
static __xdata uint8_t suspend_sent; /* 1 while suspended if the suspend sequence ran */

void suspend_power_down_kb(void) {
    if (wireless_mode == WIRELESS_UNKNOWN) {
        wireless_stop_usb();
    } else if (usb_configured || !gpio_read_pin(PORT4_3)) {
        suspend_sent = 1;
        gpio_write_pin_low(PORT7_5);
        link_suspend_begin();
        gpio_write_pin_low(PORT4_7);
        link_suspend();
    }
    suspend_power_down_user();
}

void suspend_wakeup_init_kb(void) {
    if (suspend_sent) {
        suspend_sent = 0;
        gpio_write_pin_high(PORT7_5);
        gpio_write_pin_high(PORT4_7);
        link_resume();
        /* The LCD wakes up blank after B6, so re-queue the home screen and exit setup mode (the other chip is no longer
         * displaying it). */
        if (setup_state != SETUP_OFF) {
            setup_end();
        } else {
            link_lcd_screen(LCD_SCREEN_HOME, 0);
        }
    }
    suspend_wakeup_init_user();
}

/* Before each power-down in USB suspend, led_pwm_sleep() disables LEDs and key scan, drives all strobes low, and
 * enables key wake-up if the host enabled remote wake-up (see led_pwm.h). link_sleep() puts the link pins in their
 * stock suspend state. Differences from stock: neither the roller (INT3 on P0.7) nor P4.3 wakes the MCU, and P0.6 stays
 * an input with pull-up instead of being driven high. */
void sh68f90_sleep_enter_kb(bool key_wake) {
    led_pwm_sleep(key_wake);
    link_sleep();
}

void sh68f90_sleep_exit_kb(void) {
    link_wake();
    led_pwm_wake();
}
