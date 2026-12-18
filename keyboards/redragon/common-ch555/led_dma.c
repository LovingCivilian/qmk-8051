/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "led_dma.h"
#include "led_fx.h"
#include "mcs51_isr.h"
#include "usb_device.h"

_Static_assert(LED_DMA_COMS == 16 || LED_DMA_COMS == 18, "COMs: P0 and P3, and P7.0 and P7.1 with 18");

/* LED_COMMON value of each COM, in key matrix column order (stock 1.04 table @0x3027) */
static __code const uint8_t com_select[LED_DMA_COMS] = {
    0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, // P0.0-P0.7
    0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, // P3.0-P3.7
#if LED_DMA_COMS > 16
    0x0E, 0x0F                                      // P7.0, P7.1
#endif
};

__xdata __at(LED_DMA_BUF_ADDR) uint8_t led_dma_buf[LED_DMA_COMS * LED_DMA_GROUPS * 4];
volatile __xdata uint8_t led_dma_keys[LED_DMA_COMS];
volatile __bit           led_dma_frame;
static volatile __data uint8_t led_com;
/* LED data for the COMs while the LEDs are off: all zero */
static __xdata __at(LED_DMA_BUF_ADDR + sizeof(led_dma_buf)) uint8_t led_dma_off[LED_DMA_GROUPS * 4];
static __bit led_dark;

/*
 * Loads the 32 bytes of the current COM into the LED controller (stock 1.04 @0xd686). With P
 * (PSW.0) set, MOVX A,@DPTR reads from LED_DMA instead of DPTR, and LED_DMA advances; E_DIS
 * blocks interrupts during the load.
 */
static void led_dma_load(void) __naked {
    // clang-format off
    __asm
        setb    0xae    ; E_DIS
        setb    0xd0    ; P
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        nop
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        nop
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        nop
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        movx    a,@dptr
        clr     0xae    ; E_DIS
        ret
    __endasm;
    // clang-format on
}

/*
 * Runs at the start of each inhibition period between COMs (stock 1.04 @0x7edf): selects the
 * next COM, loads its LED data, then reads the key rows on P4 with that COM driven low.
 */
#pragma save
#pragma nooverlay
MCS51_ISR(led_dma_isr, INT_NO_PWM_I2C) {
    __data uint8_t com = led_com;
    __data uint8_t rows;

    if (com == LED_DMA_COMS) {
        com = 0;
    }
    LED_COMMON = com_select[com]; // also clears bLED_IF
    /* Stock sets LED_DMA once per frame and lets it advance; here it is set for each COM, so that
     * the LEDs can switch to led_dma_off at any COM. They stay off while the device is not
     * configured: USB 2.0 allows 100 mA before SET_CONFIGURATION, and the keyboard draws up to
     * 420 mA with all LEDs at full white. */
    {
        uint16_t addr = (led_dark || !USB_EnumStatus) ? (uint16_t)led_dma_off : (uint16_t)led_dma_buf + ((uint16_t)com << 5);
        LED_DMA_H     = addr >> 8;
        LED_DMA_L     = addr & 0xFF;
    }
    led_dma_load();

    if (com < 8) {
        P0 &= ~(uint8_t)(1 << com);
    } else if (com < 16) {
        P3 &= ~(uint8_t)(1 << (com - 8));
    }
#if LED_DMA_COMS > 16
    else if (com == 16) {
        P7 |= bP7_0_DIR;
        P7 &= ~bP7_0_OUT_PU;
    } else {
        P7 |= bP7_1_DIR;
        P7 &= ~bP7_1_OUT_PU;
    }
#endif

    /* P4 to key input with pull-up, wait as stock does, read the rows */
    P4_LED_KEY = 0xFF;
    P4_MOD_OC  = 0xFF;
    __asm__("nop");
    __asm__("nop");
    (void)LED_CTRL;
    // clang-format off
    __asm
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
    __endasm;
    // clang-format on
    rows = P4;

    /* P4 back to push-pull, PWM outputs on (bLED_PWM_INHIB turned them off at the end of the
     * previous COM; this write also starts the next COM: with 0 the controller stops), all COM
     * pins high push-pull */
    P4_MOD_OC  = 0;
    P4_LED_KEY = 0;
    LED_PWM_OE = 0xFF;
    P0_MOD_OC  = 0;
    P3_MOD_OC  = 0;
    P0_DIR_PU  = 0xFF;
    P3_DIR_PU  = 0xFF;
#if LED_DMA_COMS > 16
    P7 |= bP7_0_DIR | bP7_1_DIR;
#endif
    P0 = 0xFF;
    P3 = 0xFF;
#if LED_DMA_COMS > 16
    P7 |= bP7_0_OUT_PU | bP7_1_OUT_PU;
#endif

    led_dma_keys[com] = ~rows;
    if (com == LED_DMA_COMS - 1) {
        led_dma_frame = 1;
    }
    led_com = com + 1;
}
#pragma restore

/* Stock 1.04 @0x9ecf */
void led_dma_init(void) {
    uint16_t i;

    /* Intensity 0xFF (as stock), colors 0; led_fx.c writes the colors */
    for (i = 0; i < sizeof(led_dma_buf); i++) {
        led_dma_buf[i] = (i & 3) ? 0 : 0xFF;
    }
    for (i = 0; i < sizeof(led_dma_off); i++) {
        led_dma_off[i] = 0;
    }
    led_com       = 0;
    led_dma_frame = 0;
    led_dark      = 0;

    P4        = 0xFF;
    P2        = 0xFF;
    P1        = 0xFF;
    P3        = 0xFF;
    P0        = 0xFF;
    P1_MOD_OC = 0;
    P2_MOD_OC = 0;
    P4_MOD_OC = 0;
    P3_MOD_OC = 0;
    P0_MOD_OC = 0;
#if LED_DMA_COMS > 16
    P7 |= bP7_0_DIR | bP7_1_DIR | bP7_0_OUT_PU | bP7_1_OUT_PU;
#endif

    LED_CTRL    = bLED_EN;
    LED_CYCLE   = bLED_INTEN_CYC1 | bLED_INTEN_CYC0; // 64-clock intensity PWM, 256-step color PWM, Fsys
    LED_FRAME   = bLED_INH_TMR2 | bLED_INH_TMR0;     // inhibition 8 intensity PWM cycles, no repeat
    LED_DMA_H   = (uint16_t)led_dma_buf >> 8;
    LED_DMA_L   = (uint16_t)led_dma_buf & 0xFF;
    LED_INT_ADJ = 0;
    LED_PWM_OE  = 0xFF;
    LED_COMMON  = com_select[0];
    LED_CTRL    = bLED_IE_INHIB | bLED_BLUE_EN | bLED_GREEN_EN | bLED_RED_EN | bLED_COM_AHEAD | bLED_PWM_INHIB | bLED_EN;
    LED_STATUS |= bLED_IF_SET; // first interrupt now
    IE_PWM_I2C  = 1;
    LED_RED_ADJ = 0;
    LED_GRE_ADJ = 0;
    LED_BLU_ADJ = 0;
}

/* LEDs on or off; the controller and the key scan keep running in both cases. The LEDs are also
 * off while the device is not configured (led_dma_isr). */
void led_dma_output(bool on) {
    uint8_t com;

    led_dark = !on;
    /* Off: wait for the next interrupt, which loads the all-zero data. The controller keeps the
     * data of its current COM while the MCU sleeps (ch555_sleep_enter_kb) and shows it again when it
     * restarts; stock 1.04 waits 2 ms after it clears its buffer. */
    if (!on) {
        com = led_com;
        while (led_com == com) {
        }
    }
}

/* Slot c * 8 + n is the LED in group n of COM c. */
void led_fx_set_color(uint8_t slot, uint8_t r, uint8_t g, uint8_t b) {
    __xdata uint8_t *p = led_dma_buf + ((uint16_t)slot << 2);

#ifdef LED_DMA_SWAP_RED_GREEN
    p[1] = g;
    p[2] = r;
#else
    p[1] = r;
    p[2] = g;
#endif
    p[3] = b;
}

/* Before the MCU sleeps in USB suspend (stock 1.04 @0x7955): controller off, P4 to key input with
 * pull-up and every COM low, so that a pressed key pulls its row low; with key_wake, a level change
 * on P4 wakes the MCU. */
void ch555_sleep_enter_kb(uint8_t key_wake) {
    P4_LED_KEY = 0xFF;
    P4_MOD_OC  = 0xFF;
    LED_CTRL &= ~bLED_EN;
    P0 = 0;
    P3 = 0;
#if LED_DMA_COMS > 16
    P7 &= ~(bP7_0_OUT_PU | bP7_1_OUT_PU);
#endif
    if (key_wake) {
        PORT_CFG |= bP4_IE_LEVEL;
    }
}

/* After the wake (stock 1.04 @0x79f1): COMs high, controller on; the interrupt continues with the
 * next COM. */
void ch555_sleep_exit_kb(void) {
    PORT_CFG &= ~bP4_IE_LEVEL;
    P0 = 0xFF;
    P3 = 0xFF;
#if LED_DMA_COMS > 16
    P7 |= bP7_0_OUT_PU | bP7_1_OUT_PU;
#endif
    LED_CTRL    = bLED_IE_INHIB | bLED_BLUE_EN | bLED_GREEN_EN | bLED_RED_EN | bLED_COM_AHEAD | bLED_PWM_INHIB | bLED_EN;
    LED_STATUS |= bLED_IF_SET;
}
