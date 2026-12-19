/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "k761_pro.h"
#include "led_pwm.h"
#include "link.h"
#include "usb_device.h"
#ifdef EEPROM_SH68F90_CODE_FLASH
#    include "eeprom_sh68f90_code_flash.h"
#endif

/* Saved in EEPROM alongside lighting settings:
 *   [0] roller mode (0 = volume, 1 = key LED brightness)
 *   [1] last time format set under QMK (0 = 24h, 1 = 12h; the other chip stores its own copy in flash)
 *   [2] BT channel (1-3) */
__xdata uint8_t redragon_kb_settings[REDRAGON_KB_SETTINGS];
#define roller_light redragon_kb_settings[0]
#define time_format redragon_kb_settings[1]
#define bt_channel redragon_kb_settings[2]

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
    if (bt_channel < 1 || bt_channel > 3) {
        bt_channel = 1;
    }
    link_init();
    link_lcd_set(LCD_STATUS, LCD_STATUS_WIRED);
    link_lcd_screen(LCD_SCREEN_HOME, 0);
    keyboard_post_init_user();
}

/* Consumer page usage for K761_VCMD */
#define VOICE_COMMAND 0x0CF

/* Debounced 2.4G/OFF/BT switch position from F1 reply byte 4 (link_switches_received()); MODE_NONE until two
 * consecutive replies agree. */
enum { MODE_NONE, MODE_WIRED, MODE_24G, MODE_BT };
static __xdata uint8_t k761_mode;
/* Saved protocol host driver, restored in wired mode. */
static host_driver_t *k761_usb_driver;
/* 1 while the USB device is stopped (in 2.4G/BT modes after the B4 reply, or after a USB suspend before the mode is
 * known). */
static __xdata uint8_t usb_stopped;

/* Idle sleep in 2.4G/BT modes on battery. The board sleeps once K761_IDLE_SLEEP_MS has elapsed since both the last
 * key/roller event and the last idle_time reset (mode change, USB power change, or wake from sleep). Override
 * K761_IDLE_SLEEP_MS or define K761_IDLE_SLEEP_USB (to allow sleep on USB power) in a keymap's config.h. When the
 * battery is critical, the board sleeps immediately and goes back to sleep CRITICAL_AWAKE_MS after each wake, matching
 * the K686 Pro. */
#ifndef K761_IDLE_SLEEP_MS
#    define K761_IDLE_SLEEP_MS 180000
#endif
static uint32_t idle_time;
#define CRITICAL_AWAKE_MS 1600
static uint32_t wake_time;

/* Active channel key state: which key is held (1-3 for Fn+1-Fn+3 in BT mode, LINK_KEY_24G for Fn+4 in 2.4G mode, 0 if
 * none), press timestamp, and whether pairing has started. Matching stock, releasing before PAIR_HOLD_MS connects and
 * holding for PAIR_HOLD_MS starts pairing. */
#define PAIR_HOLD_MS 3000
#define LINK_KEY_24G 4
static __xdata uint8_t  link_key;
static __xdata uint16_t link_key_time;
static __xdata uint8_t  link_key_paired;

/*
 * Low-battery handling in 2.4G/BT modes on battery (using K686 Pro thresholds, updated on each new A0 reading):
 * - Below BATTERY_LOW: sets battery_low, turning off key lighting. Each key press then blinks the M LED red for
 *   BLINK_PHASES phases of BLINK_TICKS ticks, starting lit.
 * - CRITICAL_READINGS consecutive readings below LINK_BATTERY_CRITICAL (about 2 s): sets k761_battery_critical, turning
 *   off all LEDs (LED_PWM_LIT in config.h) and putting the board to sleep (idle_task()).
 * - Recovery: a reading above BATTERY_RECOVERED, USB power, or switching to OFF clears both flags.
 */
#define BATTERY_LOW 30
#define BATTERY_RECOVERED 40
#define CRITICAL_READINGS 5
#define BLINK_PHASES 10
#define BLINK_TICKS 8
static __xdata uint8_t battery_seen;
static __xdata uint8_t battery_low;
static __xdata uint8_t critical_count;
__xdata uint8_t        k761_battery_critical;
static __xdata uint8_t blink_phases;
static __xdata uint8_t blink_ticks;
/* K761_BATT is held */
static __xdata uint8_t battery_key;

/* Release held keys through the outgoing mode's driver; in 2.4G/BT modes, link.c drains those releases before sending
 * B4. Switching to wired restarts the USB device if stopped; switching to 2.4G/BT stops it on the B4 reply
 * (link_radio_connecting()), matching stock. */
static void set_mode(uint8_t mode) {
    clear_keyboard();
    link_key  = 0;
    idle_time = timer_read32();
    if (mode == MODE_WIRED) {
        host_set_driver(k761_usb_driver);
        if (usb_stopped) {
            usb_device_init();
            usb_stopped = 0;
        }
        link_connect(LINK_MODE_WIRED);
    } else {
        host_set_driver(&link_driver);
        link_connect(mode == MODE_BT ? LINK_MODE_BT(bt_channel) : LINK_MODE_24G);
    }
    k761_mode = mode;
}

void link_radio_connecting(void) {
    if (!usb_stopped) {
        usb_device_stop();
        usb_stopped = 1;
    }
}

/* Channel key mapping: 1-3 select BT1-BT3 (saved to EEPROM) and LINK_KEY_24G selects 2.4G. */
static void select_channel(uint8_t key, uint8_t pair) {
    uint8_t mode = LINK_MODE_24G;

    if (key != LINK_KEY_24G) {
        if (bt_channel != key) {
            bt_channel = key;
            redragon_save_settings();
        }
        mode = LINK_MODE_BT(key);
    }
    if (pair) {
        link_pair(mode);
    } else {
        link_connect(mode);
    }
}

/* K761_ATAB (matches stock firmware): the first press holds Alt. If triggered from a layer above the base layer, Alt is
 * released when that layer turns off; otherwise, it is released ALT_TAB_TIMEOUT ms after the last release. The stock
 * firmware counts 400 key-processing passes (2 per 4.2 ms LED frame, or 840 ms). */
#define ALT_TAB_TIMEOUT 840
static bool          alt_tab_active;
static bool          alt_tab_held;
static layer_state_t alt_tab_layers;
static uint16_t      alt_tab_time;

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
        link_lcd_screen(keycode == K761_RLUP ? LCD_SCREEN_TIME_UP : LCD_SCREEN_TIME_DOWN, SETUP_STEP_RESERVE);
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
    if (record->event.pressed && battery_low) {
        blink_phases = BLINK_PHASES;
        blink_ticks  = 0;
    }
    if (!process_record_user(keycode, record) || !redragon_process_record(keycode, record)) {
        return false;
    }
    switch (keycode) {
        case K761_ATAB:
            if (record->event.pressed) {
                if (!alt_tab_active) {
                    alt_tab_layers = layer_state;
                    register_code(KC_LALT);
                    alt_tab_active = true;
                }
                register_code(KC_TAB);
            } else {
                unregister_code(KC_TAB);
                alt_tab_time = timer_read();
            }
            alt_tab_held = record->event.pressed;
            return false;
        case K761_RLMD:
            if (record->event.pressed) {
                roller_light = !roller_light;
                redragon_save_settings();
            }
            return false;
        case K761_RLDN:
        case K761_RLUP:
            if (!record->event.pressed) {
                unregister_code(keycode == K761_RLDN ? KC_VOLD : KC_VOLU);
            } else if (setup_state != SETUP_OFF) {
                setup_step(keycode);
            } else if (roller_light) {
                led_fx_adjust(LED_FX_VAL, keycode == K761_RLDN);
                redragon_save_settings();
            } else {
                register_code(keycode == K761_RLDN ? KC_VOLD : KC_VOLU);
            }
            return false;
        /* A short press triggers on release, matching the stock firmware. Releasing the hold that opened setup is
         * ignored, and presses during setup trigger immediately. */
        case K761_RLPR:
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
        case K761_VCMD:
            host_consumer_send(record->event.pressed ? VOICE_COMMAND : 0);
            return false;
        case K761_BT1:
        case K761_BT2:
        case K761_BT3:
        case K761_24G: {
            uint8_t key = keycode - K761_BT1 + 1;

            if (record->event.pressed) {
                if (k761_mode == (key == LINK_KEY_24G ? MODE_24G : MODE_BT)) {
                    link_key        = key;
                    link_key_time   = timer_read();
                    link_key_paired = 0;
                }
            } else if (link_key == key) {
                if (!link_key_paired) {
                    select_channel(key, 0);
                }
                link_key = 0;
            }
            return false;
        }
        case K761_BATT:
            battery_key = record->event.pressed;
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
static __xdata uint8_t mode_next;
static __xdata uint8_t mode_replies;

void link_switches_received(uint8_t switches) {
    uint8_t mac  = (switches & LINK_SW_MAC) ? 1 : 0;
    uint8_t mode = (switches & LINK_SW_MODE) == LINK_SW_MODE ? MODE_WIRED : !(switches & LINK_SW_BT) ? MODE_24G : MODE_BT;

    if (mode != mode_next) {
        mode_next    = mode;
        mode_replies = 1;
    } else if (mode_replies < SWITCH_REPLIES && ++mode_replies == SWITCH_REPLIES && mode != k761_mode) {
        set_mode(mode);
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
 * M LED at matrix (16, 3), updated every TICK_MS (stock 0x06FB). Color bitmask: 1 = red, 2 = green, 4 = blue, each
 * driven at INDICATOR_VAL.
 * - On USB power (all modes): red while charging, green when full (F1 reply byte 3, bit 0).
 * - In 2.4G/BT modes: mode color (2.4G = R+G, BT1 = B, BT2 = G+B, BT3 = R+B) blinks with a half-period of 8 ticks while
 *   pairing and 25 ticks while connecting, overriding the charge colors. Once connected, it stays steady on battery
 *   (except during the low-battery blink), while USB power shows the charge colors.
 */
#define M_LED_SLOT (16 * LED_FX_ROWS + 3)
#define TICK_MS 20
#define RED 1
#define GREEN 2
static __code const uint8_t mode_colors[4] = {3, 4, 6, 5};
static __xdata uint16_t     tick_time;
static __xdata uint8_t      m_led = 0xFF;
static __xdata uint8_t      link_blink_ticks;
static __xdata uint8_t      link_blink_on;

static void m_led_task(void) {
    uint8_t c    = 0;
    uint8_t half = link_state == LINK_PAIRING ? 8 : link_state == LINK_CONNECTING ? 25 : 0;
    uint8_t low  = 0;

    if (link_usb_power == 1) {
        c = link_charge == LINK_CHARGE_UNKNOWN ? (m_led == 0xFF ? 0 : m_led) : (link_charge & 1) ? GREEN : RED;
    } else if (blink_phases) {
        low = 1;
        if (!(blink_phases & 1)) {
            c = RED;
        }
        if (++blink_ticks >= BLINK_TICKS) {
            blink_ticks = 0;
            blink_phases--;
        }
    }
    if (k761_mode == MODE_24G || k761_mode == MODE_BT) {
        if (half) {
            if (++link_blink_ticks >= half) {
                link_blink_ticks = 0;
                link_blink_on    = !link_blink_on;
            }
            c = link_blink_on ? mode_colors[k761_mode == MODE_BT ? bt_channel : 0] : 0;
        } else if (link_state == LINK_CONNECTED && link_usb_power == 0 && !low) {
            c = mode_colors[k761_mode == MODE_BT ? bt_channel : 0];
        }
    }
    if (c != m_led) {
        m_led = c;
        led_fx_set_color(M_LED_SLOT, c & 1 ? INDICATOR_VAL : 0, c & 2 ? INDICATOR_VAL : 0, c & 4 ? INDICATOR_VAL : 0);
    }
}

/* Updates battery state on each new A0 reading (link_battery_count). */
static void battery_task(void) {
    uint8_t p = link_battery;

    if (link_usb_power != 0 || k761_mode < MODE_24G) {
        battery_low           = 0;
        critical_count        = 0;
        k761_battery_critical = 0;
        blink_phases          = 0;
        battery_seen          = link_battery_count;
        return;
    }
    if (battery_seen == link_battery_count) {
        return;
    }
    battery_seen = link_battery_count;
    if (p < BATTERY_LOW) {
        battery_low = 1;
    } else if (p > BATTERY_RECOVERED) {
        battery_low           = 0;
        k761_battery_critical = 0;
    }
    if (p >= LINK_BATTERY_CRITICAL) {
        critical_count = 0;
    } else if (critical_count < CRITICAL_READINGS && ++critical_count == CRITICAL_READINGS) {
        k761_battery_critical = 1;
    }
}

/*
 * Key lighting overrides:
 * - Holding K761_BATT in 2.4G or BT mode displays the battery percentage on the number row, with all other keys off.
 *   The 11 keys (Grave, 1-9, 0; matrix rows 0-10, col 1) represent 0-100% in 10% steps. Keys at or below the current
 *   level are fully lit, and the next key shows the remainder in tenths (e.g., at 87%, Grave through 8 are fully lit
 *   and 9 is at 7/10 brightness). Colors fade from red at Grave to green at 0. percent_val[f] maps tenths of brightness
 *   (0-10) to perceptually linear PWM values (CIE 1931 lightness).
 * - At low battery, all keys are off unless K761_BATT is held.
 */
#define NUMBER_ROW 1
#define NUMBER_KEYS 11
#define NO_PERCENT 0xFF
static __code const uint8_t key_red[NUMBER_KEYS]   = {255, 255, 255, 255, 255, 255, 207, 151, 103, 47, 0};
static __code const uint8_t key_green[NUMBER_KEYS] = {0, 48, 104, 152, 208, 255, 255, 255, 255, 255, 255};
static __code const uint8_t percent_val[11]        = {0, 3, 8, 16, 29, 47, 72, 104, 145, 195, 255};
/* Approximates a * b / 255 (exact at b = 0 and b = 255; up to 1 too high in between). */
#define SCALE8(a, b) ((uint8_t)(((uint16_t)(a) * (b) + (a)) >> 8))
static __xdata uint8_t display_percent = NO_PERCENT;
static __xdata uint8_t light_off;

static void display_task(void) {
    uint8_t p = NO_PERCENT;

    if (battery_key && k761_mode >= MODE_24G) {
        p = link_battery;
    }
    if (p != display_percent || battery_low != light_off) {
        display_percent = p;
        light_off       = battery_low;
        led_fx_refresh();
    }
}

void led_fx_color(uint8_t slot, __data uint8_t *rgb) {
    uint8_t k, f, t, v;

    if (display_percent != NO_PERCENT) {
        k = slot / LED_FX_ROWS;
        if (slot - k * LED_FX_ROWS == NUMBER_ROW && k < NUMBER_KEYS) {
            t      = display_percent + 10;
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

/* Idle sleep matching the stock sequence (0x6D0C), without the 1 s LED fade or F0 frames. Run the USB suspend sequence
 * (P7.5 low, drain key releases, P4.7 low, B6), then disable LEDs and key scan (all strobes low), configure link pins
 * for suspend, remove roller input pull-ups, drive USB pins low, and enter power-down with the PLL and USB regulator
 * (REGCON) off. INT4 wakes the MCU on either edge of key inputs or P4.3 (USB power), matching stock; the roller does
 * not wake it. On wake, restart the link via link_resume(). */
#define IT4_BOTH 0xC0
#define INT43 0x08
#define ROLLER_PULLUPS 0xC0
#define USB_PINS 0x03

static void idle_sleep(void) {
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
    idle_time = timer_read32();
    wake_time = idle_time;
}

/* Don't sleep while an EEPROM save is pending or in progress; its delay timer stops in power-down. */
#ifdef EEPROM_SH68F90_CODE_FLASH
#    define EEPROM_BUSY() eeprom_code_flash_busy()
#else
#    define EEPROM_BUSY() false
#endif
static __xdata uint8_t usb_power_seen = LINK_USB_POWER_UNKNOWN;

static void idle_task(void) {
    if (link_usb_power != usb_power_seen) {
        usb_power_seen = link_usb_power;
        idle_time      = timer_read32();
    }
    if (k761_mode < MODE_24G || !usb_stopped || EEPROM_BUSY()) {
        return;
    }
#ifndef K761_IDLE_SLEEP_USB
    if (link_usb_power != 0) {
        return;
    }
#endif
    if (k761_battery_critical ? timer_elapsed32(wake_time) >= CRITICAL_AWAKE_MS : timer_elapsed32(idle_time) >= K761_IDLE_SLEEP_MS && last_input_activity_elapsed() >= K761_IDLE_SLEEP_MS) {
        idle_sleep();
    }
}

/* Build the LCD status byte (stock 0x006E): 01 for wired; for 2.4G/BT, 02 + link state (04 pairing, 08 connecting, 0C
 * connected) + channel (10/20/30 for BT1-BT3). Add 80 in MAC mode. */
static void status_task(void) {
    uint8_t v = LCD_STATUS_WIRED;

    if (k761_mode >= MODE_24G) {
        v = LCD_STATUS_RADIO;
        if (link_state == LINK_PAIRING) {
            v += LCD_STATUS_PAIRING;
        } else if (link_state == LINK_CONNECTING) {
            v += LCD_STATUS_CONNECTING;
        } else if (link_state == LINK_CONNECTED) {
            v += LCD_STATUS_CONNECTED;
        }
        if (k761_mode == MODE_BT) {
            v += bt_channel << 4;
        }
    }
    if (mac_state == 1) {
        v |= LCD_STATUS_MAC;
    }
    link_lcd_set(LCD_STATUS, v);
}

void housekeeping_task_kb(void) {
    if (!k761_usb_driver) {
        k761_usb_driver = host_get_driver();
    }
    if (link_key && !link_key_paired && timer_elapsed(link_key_time) >= PAIR_HOLD_MS) {
        select_channel(link_key, 1);
        link_key_paired = 1;
    }
    if (alt_tab_active && (alt_tab_layers ? (layer_state & alt_tab_layers) != alt_tab_layers : !alt_tab_held && timer_elapsed(alt_tab_time) >= ALT_TAB_TIMEOUT)) {
        unregister_code(KC_LALT);
        alt_tab_active = false;
    }
    redragon_task();
    setup_task();
    /* MAC mode clears Win Lock in link_switches_received(), so the Win Lock bit is set only in WIN mode, matching the
     * stock firmware. */
    link_lcd_set(LCD_LOCKS, (host_keyboard_leds() & 0x07) | (keymap_config.no_gui ? LCD_LOCKS_WIN_LOCK : 0));
    link_lcd_set(LCD_ROLLER, roller_light ? LCD_ROLLER_LIGHT : LCD_ROLLER_VOLUME);
    status_task();
    link_task();
    if (timer_elapsed(tick_time) >= TICK_MS) {
        tick_time = timer_read();
        battery_task();
        m_led_task();
        display_task();
        idle_task();
    }
}

/*
 * Matches the stock USB suspend sequence, without F0 frames (their purpose is unknown, and they made no difference on a
 * USB meter that does not read much below 20 mA). Drives P7.5 low, calls link_suspend_begin(), drives P4.7 low, and
 * calls link_suspend() to send B6. On bus resume, drives both pins high and restarts the link.
 *
 * If suspend fires before two F1 replies have determined the mode, stop the USB device instead of powering down so the
 * MCU can finish reading the switches; set_mode() restarts USB in wired mode. (The USB controller signals suspend on an
 * idle bus between attach and the first bus reset, as well as with no host on battery or a charger.)
 *
 * Also skip this sequence if suspend fires before USB configuration while P4.3 shows USB power: sending B6 there blanks
 * the LCD at plug-in (stock only suspends after 5 s without SOF). Booting on battery with no cable still runs the
 * sequence and sends B6.
 */
static __xdata uint8_t suspend_sent; /* 1 while suspended if the suspend sequence ran */

void suspend_power_down_kb(void) {
    if (k761_mode == MODE_NONE) {
        usb_device_stop();
        usb_stopped = 1;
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
