# Redragon K689-RGB-PRO Wyvern

The K689-RGB-PRO is a full-size ANSI mechanical keyboard with four extra shortcut keys above the numpad, a MAC/WIN switch, and a battery for 2.4 GHz and Bluetooth modes. It uses a Sinowealth SH68F90A microcontroller. A second chip, a Beken BK3632, handles the radio, and QMK communicates with it over a serial link. Because other keyboards may share its stock `258a:010c` USB ID, check the label on the back to make sure the model number starts with **K689** and ends with **-RGB-PRO** (for example, `K689WBO-RGB-PRO`).

- **Keyboard Maintainer:** [mdmower](https://github.com/mdmower)
- **Hardware Supported:** Redragon K689WBO-RGB-PRO with Sinowealth SH68F90A MCU (stock `258a:010c`, QMK `5244:1689`)
- **Status:** Tested on Linux (wired, 2.4G, and Bluetooth)

Before flashing for the first time, follow the [Prerequisites](../../../readme.md#prerequisites) and [Getting Started](../../../readme.md#getting-started) sections in the top-level README to install the Sinowealth ISP udev rule (on Linux) and back up your stock firmware. Set the mode switch to **OFF** whenever backing up or flashing, as both stock firmware and QMK disable USB in 2.4G and Bluetooth modes. Then, build and flash QMK:

```sh
# Build and flash the default keymap (or pass -km via for the VIA keymap); reboots into the ISP bootloader automatically
qmk flash -kb redragon/k689_pro -km default
```

## Bootloader

With the mode switch at **OFF**, enter the Sinowealth ISP bootloader (`0603:1020`) in one of three ways:

- **Automatic via script:** Run `util/sinowealth_flash.py` with `backup` or `flash` (from stock firmware or QMK)
- **Keymap shortcut:** Press **Fn+Esc** (`QK_BOOT`) while QMK is running
- **Plug-in reset:** Hold **Esc** while you plug in the keyboard (QMK only)

## Keymaps and Lighting

- **Keymaps:** `default` and `via` ([redragon_k689_pro_via.json](keymaps/via/redragon_k689_pro_via.json), ~970 bytes available for macros). The `via` keymap has the four layers of `default`. Layers 0 and 1 are the WIN base and Fn layers, and layers 2 and 3 are the MAC base and Fn layers.
- **Free flash space:** 19.8 KB (`default`, store at `0xEA00–0xEDFF`), 8.7 KB (`via`, store at `0xDE00–0xEDFF`).
- **Base layer:** Full-size ANSI layout (`LAYOUT_fullsize_ansi`) and four dedicated keys above the numpad: **Mute**, **Calculator**, **Lock Screen** (`Win+L`), and **Show Desktop** (`Win+D`). Lock Screen and Show Desktop still work when Win Lock is on.
- **Mode switch:** **OFF** selects wired USB mode, **2.4G** connects to the USB receiver, and **BT** connects to the host on the selected Bluetooth channel (BT1–BT3, advertising as "K689 Wyvern Pro BT5.0" for Bluetooth LE and "K689 Wyvern Pro BT3.0" for classic Bluetooth). In **2.4G** and **BT** modes, the USB port is used only for charging.
- **MAC/WIN switch:** At **WIN**, F1–F12 send F1–F12, and Fn+F1–F12 send the functions on the keycaps. At **MAC**, F1–F12 send the Mac functions, Fn+F1–F12 send F1–F12, and Left Win, Left Alt, Right Alt, and Right Ctrl send Option, Command, Right Command, and Right Option. At MAC the keyboard also turns Win Lock off.
- **Mac functions (F1–F12 at MAC):** Screen brightness down (`F1`), screen brightness up (`F2`), Ctrl+Up (`F3`), Voice Command (`F4`, consumer usage `0xCF`), F11 (`F5`), Command+Space (`F6`), Previous (`F7`), Play/Pause (`F8`), Next (`F9`), Mute (`F10`), Volume Down (`F11`), Volume Up (`F12`).
- **Fn layer:**
    - **Fn+F1–F12 (WIN):** Screen brightness down (`F1`), screen brightness up (`F2`), Alt+Tab (`F3`), Win+H (`F4`), Win+D (`F5`), Search (`F6`), Previous (`F7`), Play/Pause (`F8`), Next (`F9`), Mute (`F10`), Volume Down (`F11`), and Volume Up (`F12`). For Alt+Tab, Alt stays held until you release Fn, so each press of `F3` moves to the next window. Win+H and Win+D still work when Win Lock is on.
    - **Fn+Esc** (bootloader), **Fn+Win** (Win Lock, WIN only), **Fn+Ctrl+Backspace** (clear saved settings and Bluetooth pairings), and **Fn+Ins/Home/PgUp/Del/End/PgDn** (key lighting controls).
    - **Fn+Q/W/E (BT mode):** Tap to select Bluetooth channel 1–3; hold for 3 seconds to start pairing on that channel.
    - **Fn+R (2.4G mode):** Tap to connect to the receiver; hold for 3 seconds to pair a receiver.
    - **Fn+App (2.4G and BT modes):** Hold to show the battery level on the number row (see [Battery and Sleep](#battery-and-sleep)).
- **Indicators:** The Num Lock, Caps Lock, and Scroll Lock LEDs to the right of the up arrow reflect the host's lock states. With USB power, the M indicator below them is red while charging, and otherwise white in **OFF** mode or the channel color in **2.4G** and **BT** modes. On battery power, it is green in **2.4G** mode, and blue, cyan, or purple for BT1–BT3; it blinks rapidly while pairing, blinks slowly while connecting, stays solid once connected, and is off otherwise. Even on USB power, it blinks in the mode's color while pairing or connecting. The low-battery blink (see [Battery and Sleep](#battery-and-sleep)) overrides all of these.

See [Using the Keyboard](../../../readme.md#using-the-keyboard) for VIA setup, backing up and restoring code flash settings (`--settings`), key lighting shortcuts, and the full list of lighting modes.

## Battery and Sleep

Battery monitoring and idle sleep apply only in **2.4G** and **BT** modes on battery power. On USB power, the keyboard stays awake, and the battery level is unavailable because the radio's reading does not reflect the actual charge.

- **Battery level:** Hold **Fn+App** to show the battery level on the number row, temporarily overriding the key lighting. **Backtick (\`)** represents 0%, **1** is 10%, **2** is 20%, ..., and **0** is 100%, transitioning from red to green. Each key is fully lit when the battery is at or above that key's percentage, and the key after the last fully lit one scales in brightness to show progress toward the next 10%. For example, at 87%, **Backtick (\`)** through **8** are fully lit, **9** is at 70% brightness, and **0** is off. The keyboard also reports the battery level to the radio so Bluetooth hosts can display it.
- **Low battery:** Below 30%, key lighting turns off and each key press blinks the M indicator red. If the level stays below 10% for 2 seconds, all LEDs turn off and the keyboard sleeps; pressing a key wakes it for 1.6 seconds before it sleeps again. Normal operation resumes when the battery reaches 40% or when USB power is connected.
- **Idle sleep:** After 3 minutes without a key press, the LEDs turn off and the keyboard sleeps. Pressing any key or connecting USB power wakes it. Define `WIRELESS_IDLE_SLEEP_MS` in a keymap's `config.h` to change the timeout.

## Board-Specific Limitations

In addition to the general [8051 platform limitations](../../../readme.md#known-limitations):

- **Tap and one-shot keys:** Disabled in all K689 Pro keymaps (`NO_ACTION_TAPPING` and `NO_ACTION_ONESHOT` in `config.h`) to save flash space.
- **NKRO keycode range:** The K689 Pro's NKRO report has a 14-byte bitmap (`NKRO_REPORT_BITS = 14`) so that it fits the shared 16-byte USB endpoint, and the bitmap covers usages up to `F20`. Keycodes above `F20`, such as `F21–F24` and the international and language keys, are sent only while NKRO is off.
- **No debug console:** `print` and the QMK console are unavailable (`NO_PRINT`).

## Hardware

- **MCU:** Sinowealth SH68F90A at 24 MHz, 64 KB code flash in 512-byte sectors, 4 KB xRAM (stock firmware `bcdDevice` `0x2004`).
- **Key matrix:** 21 rows × 6 columns. The PWM0 interrupt handler ([led_pwm.c](../common-sh68f90/led_pwm.c)) drives the rows `P6.0–P6.7, P5.0–P5.2, P5.7, P4.0, P4.2, P4.3, P4.5, P4.6, P7.4, P0.5–P0.7` low one at a time and reads the columns `P7.0–P7.3, P5.3, P5.4`, which are inputs with pull-ups. Esc is at `(P6.0, P7.0)`.
- **LEDs:** An LED matrix with the key matrix rows as its columns and one PWM channel per color. LED rows 0 and 1 are on `P1.0–P1.5`, rows 2 and 3 on `P2.0–P2.5`, row 4 on `P3.3–P3.5`, and row 5 on `P3.0–P3.2`. Num Lock, Caps Lock, and Scroll Lock share the green, red, and blue channels at matrix row 14, column 3; the M indicator is at row 15, column 3. All LEDs are off while `P4.1` is high; QMK drives it low while running and high during USB suspend and sleep.
- **Switches (inputs with pull-ups):** MAC/WIN switch on `P7.6` (low at MAC), and mode switch on `P0.3` (low at 2.4G) and `P0.4` (low at BT).
- **Power and radio:** `P4.4` is high with USB power, and `P7.7` is low while the battery charges. The radio chip communicates over UART on `P5.5` (TXD) and `P5.6` (RXD); the MCU drives `P0.2` low while sending a frame, and the radio drives `P4.7` low while sending a frame. The MCU does not measure the battery directly; instead, the radio reports battery readings in its status frames.
