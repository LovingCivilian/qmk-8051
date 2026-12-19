# Redragon K761-RGB-PRO Wyvern LCD

Full-size 104-key ANSI mechanical keyboard with a knob, a WIN/MAC switch, a color LCD, and a battery for its 2.4 GHz and Bluetooth modes, using a Sinowealth SH68F90A microcontroller. A second chip, a Sinowealth SH87F8818, handles the LCD and radio, and QMK communicates with it over a serial link.

- **Keyboard Maintainer:** [mdmower](https://github.com/mdmower)
- **Hardware Supported:** Redragon K761WG-RGB-PRO with Sinowealth SH68F90A MCU (stock `258a:019d`, QMK `5244:1761`)
- **Status:** Tested on Linux (wired, 2.4G, and Bluetooth)

Before flashing for the first time, follow the [Prerequisites](../../../readme.md#prerequisites) and [Getting Started](../../../readme.md#getting-started) sections in the top-level README to install the Sinowealth ISP udev rule (on Linux) and back up your stock firmware. Set the mode switch to **OFF** whenever backing up or flashing, as both stock firmware and QMK disable USB in 2.4G and Bluetooth modes. Then, build and flash QMK:

```sh
# Build and flash the default keymap (or pass -km via for the VIA keymap); reboots into the ISP bootloader automatically
qmk flash -kb redragon/k761_pro -km default
```

## Bootloader

With the mode switch at **OFF**, enter the Sinowealth ISP bootloader (`0603:1020`) in one of three ways:

- **Automatic via script:** Run `util/sinowealth_flash.py` with `backup` or `flash` (from stock firmware or QMK)
- **Keymap shortcut:** Press **Fn+Esc** (`QK_BOOT`) while QMK is running
- **Plug-in reset:** Hold **Esc** while you plug in the keyboard (QMK only)

## Keymaps and Lighting

- **Keymaps:** `default` and `via` ([redragon_k761_pro_via.json](keymaps/via/redragon_k761_pro_via.json), ~950 bytes available for macros). Both keymaps have four layers: layers 0 and 1 are the WIN base and Fn layers, and layers 2 and 3 are the MAC base and Fn layers. VIA shows the knob as encoder 0.
- **Free flash space:** 17.3 KB (`default`, store at `0xEA00–0xEDFF`), 5.2 KB (`via`, store at `0xDE00–0xEDFF`).
- **Base layer:** Full-size ANSI layout (`LAYOUT_fullsize_ansi`) and the knob at the top right.
- **Mode switch:** **OFF** selects wired USB mode, **2.4G** connects to the USB receiver, and **BT** connects to the host on the selected Bluetooth channel (BT1–BT3, advertising as "K761 LCD Pro BT5.0"). In **2.4G** and **BT** modes, the USB port is used only for charging.
- **MAC/WIN switch:** At **WIN**, F1–F12 send F1–F12, and Fn+F1–F12 send the functions on the keycaps. At **MAC**, F1–F12 send the Mac functions, Fn+F1–F12 send F1–F12, and Left Win, Left Alt, Right Alt, and Right Ctrl send Option, Command, Right Command, and Right Option. At MAC the keyboard also turns Win Lock off.
- **Mac functions (F1–F12 at MAC):** Screen brightness down (`F1`), screen brightness up (`F2`), Ctrl+Up (`F3`), Voice Command (`F4`, consumer usage `0xCF`), F11 (`F5`), Command+Space (`F6`), Previous (`F7`), Play/Pause (`F8`), Next (`F9`), Mute (`F10`), Volume Down (`F11`), Volume Up (`F12`).
- **Fn layer:**
    - **Fn+F1–F12 (WIN):** Screen brightness down (`F1`), screen brightness up (`F2`), Alt+Tab (`F3`), Win+H (`F4`), Win+D (`F5`), Search (`F6`), Previous (`F7`), Play/Pause (`F8`), Next (`F9`), Mute (`F10`), Volume Down (`F11`), and Volume Up (`F12`). For Alt+Tab, Alt stays held until you release Fn, so each press of `F3` moves to the next window. Win+H and Win+D still work when Win Lock is on.
    - **Fn+Esc** (bootloader), **Fn+Win** (Win Lock, WIN only), **Fn+Ctrl+Backspace** (clear saved settings), **Fn+knob press** (knob mode), and **Fn+Ins/Home/PgUp/Del/End/PgDn** (key lighting controls).
    - **Fn+1–3 (BT mode):** Tap to select Bluetooth channel 1–3; hold for 3 seconds to start pairing on that channel.
    - **Fn+4 (2.4G mode):** Tap to connect to the receiver; hold for 3 seconds to pair a receiver.
    - **Fn+App (2.4G and BT modes):** Hold to show the battery level on the number row (see [Battery and Sleep](#battery-and-sleep)).
- **Indicators:** The Num Lock, Caps Lock, and Scroll Lock LEDs to the right of the arrow keys reflect the host's lock states. With USB power, the M indicator is red while charging and green otherwise. On battery power, it is yellow in **2.4G** mode, and blue, cyan, or magenta for BT1–BT3; it blinks rapidly while pairing, blinks slowly while connecting, and stays solid once connected. Even on USB power, it blinks in the mode's color while pairing or connecting.

See [Using the Keyboard](../../../readme.md#using-the-keyboard) for VIA setup, backing up and restoring code flash settings (`--settings`), key lighting shortcuts, and the full list of lighting modes.

### Knob

**Fn+knob press** switches the knob between volume mode and brightness mode. The keyboard saves the mode with the lighting settings. Pressing and holding the knob down for 2 seconds opens the date and time setup (see [LCD](#lcd)).

| Action | Volume Mode (default) | Brightness Mode                   |
| ------ | --------------------- | --------------------------------- |
| Turn   | Volume down / up      | Key lighting brightness down / up |
| Press  | Mute                  | Key lighting on / off             |

## Battery and Sleep

Low-battery warnings and idle sleep apply only in **2.4G** and **BT** modes on battery power. On USB power, the keyboard stays awake.

- **Battery level:** Hold **Fn+App** to show the battery level on the number row, temporarily overriding the key lighting. **Backtick (\`)** represents 0%, **1** is 10%, **2** is 20%, ..., and **0** is 100%, transitioning from red to green. Each key is fully lit when the battery is at or above that key's percentage, and the key after the last fully lit one scales in brightness to show progress toward the next 10%. For example, at 87%, **Backtick (\`)** through **8** are fully lit, **9** is at 70% brightness, and **0** is off.
- **Low battery:** Below 30%, key lighting turns off and each key press blinks the M indicator red. If it stays below 10% for 2 seconds, all LEDs and the LCD turn off and the keyboard goes to sleep; pressing a key wakes it for 1.6 seconds before it goes back to sleep. Normal operation resumes once the battery reaches 40% or when USB power is connected.
- **Idle sleep:** After 3 minutes without a key press or knob turn, the LEDs and LCD turn off and the keyboard goes to sleep. Pressing any key (including the knob) or connecting USB power wakes it; turning the knob does not. Define `WIRELESS_IDLE_SLEEP_MS` in your keymap's `config.h` to change the timeout.

## LCD

A second chip, a Sinowealth SH87F8818, renders LCD frames on its own using its stock firmware. QMK sends simple controls to update statuses that it displays. Only the home screen is supported, which shows the date and time, battery level (with a charging bolt while charging), Caps Lock and Win Lock states, WIN/MAC mode, a connection icon (wired, 2.4G, or Bluetooth channel), and the knob mode (due to lack of configurability, a list icon is used to represent the knob's "brightness mode"). The screen turns off when the computer is suspended and turns back on when it resumes.

To set the date, time, and time format:

1. Hold the knob down for 2 seconds to open the time format screen. Turn the knob to pick 12H or 24H and press to accept.
2. After the time format is confirmed, a date and time setting screen appears. Turn the knob to change values and press the knob to accept each.
3. After the final field is confirmed, the date and time are saved and you return to the home screen.

If you do not turn/press the knob for 30 seconds, the LCD returns to the home screen without changing the clock. While setup is open, the knob does not send inputs to the computer.

## Board-Specific Limitations

In addition to the general [8051 platform limitations](../../../readme.md#known-limitations):

- **Tap and one-shot keys:** Disabled in all K761 Pro keymaps (`NO_ACTION_TAPPING` and `NO_ACTION_ONESHOT` in `config.h`) to save flash space.
- **Vendor software features:** Screen image uploads, time sync from the app, and key remapping in the vendor software do not work with QMK. To use them, restore the stock firmware, then flash QMK again afterward.
- **LCD menu:** The second chip's built-in menu (for the home screen, lighting, and language) is not available; QMK only opens the time format and time set screens.
- **Wake from suspend:** Pressing any key, including the knob, wakes the computer, but turning the knob does not.
- **NKRO keycode range:** To fit inside the shared 16-byte USB endpoint, the NKRO report uses a 14-byte bitmap (`NKRO_REPORT_BITS = 14`), which covers usages up to `F20`. Keycodes above `F20` (such as `F21–F24` and the international and language keys) only work when NKRO is off.
- **No debug console:** `print` and the QMK console are disabled (`NO_PRINT`).

## Hardware

- **MCU:** Sinowealth SH68F90A at 24 MHz, 64 KB code flash in 512-byte sectors, 4 KB xRAM (stock firmware `bcdDevice` `0x1006`).
- **Key matrix:** 21 rows x 6 columns. The PWM0 interrupt handler ([led_pwm.c](../common-sh68f90/led_pwm.c)) drives rows `P6.0–P6.7, P5.0–P5.2, P5.7, P4.0, P4.2, P4.4–P4.6, P7.4, P0.4, P0.3, P0.2` low one at a time and reads columns `P7.0–P7.3, P5.3, P5.4` as inputs with pull-ups. Esc is at `(P6.0, P7.0)` and the knob press is at `(P7.4, P7.0)`.
- **LEDs:** Shared-column LED matrix that uses the key matrix rows as its columns, with one PWM channel per color. LED rows 0 and 1 are on `P1.0–P1.5`, rows 2 and 3 on `P2.0–P2.5`, row 4 on `P3.3–P3.5`, and row 5 on `P3.0–P3.2`. Num Lock, Caps Lock, and Scroll Lock share the blue, green, and red channels at matrix row 14, column 3; the M indicator is at row 16, column 3.
- **Knob:** `P0.6` and `P0.7` (inputs with pull-ups).
- **Second chip:** A Sinowealth SH87F8818 drives the LCD and radio, reads both slide switches, and monitors the battery. The MCU talks to it over UART on `P5.5` (TXD) and `P5.6` (RXD), pulling `P4.1` low before each frame except LCD updates. QMK polls it for switch positions and battery level, and sends back status values for the LCD. `P4.3` is high when USB power is present.
