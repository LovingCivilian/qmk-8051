# Redragon K686-RGB-PRO Eisa

The K686-RGB-PRO is a 98-key ANSI mechanical keyboard with a knob, a MAC/WIN switch, and a battery for 2.4 GHz and Bluetooth modes. It uses a Sinowealth SH68F90A microcontroller. Because other keyboards may share its stock `258a:010c` USB ID, check the label on the back to make sure the model number starts with **K686** and ends with **-RGB-PRO** (for example, `K686WB-RGB-PRO`).

- **Keyboard Maintainer:** [mdmower](https://github.com/mdmower)
- **Hardware Supported:** Redragon K686WB-RGB-PRO with Sinowealth SH68F90A MCU (stock `258a:010c`, QMK `5244:1686`)
- **Status:** Tested on Linux (wired, 2.4G, and Bluetooth) and Windows 11 (wired)

Before flashing for the first time, follow the [Prerequisites](../../../readme.md#prerequisites) and [Getting Started](../../../readme.md#getting-started) sections in the top-level README to install the Sinowealth ISP udev rule (on Linux) and back up your stock firmware. Set the mode switch to **OFF** whenever backing up or flashing, as both stock firmware and QMK disable USB in 2.4G and Bluetooth modes. Then, build and flash QMK:

```sh
# Build and flash the default keymap (or pass -km via for the VIA keymap); reboots into the ISP bootloader automatically
qmk flash -kb redragon/k686_pro -km default
```

## Bootloader

With the mode switch at **OFF**, enter the Sinowealth ISP bootloader (`0603:1020`) in one of three ways:

- **Automatic via script:** Run `util/sinowealth_flash.py` with `backup` or `flash` (from stock firmware or QMK)
- **Keymap shortcut:** Press **Fn+Esc** (`QK_BOOT`) while QMK is running
- **Plug-in reset:** Hold **Esc** while you plug in the keyboard (QMK only)

## Keymaps and Lighting

- **Keymaps:** `default` and `via` ([redragon_k686_pro_via.json](keymaps/via/redragon_k686_pro_via.json), ~1050 bytes available for macros). Both keymaps share the same four layers: layers 0 and 1 are the WIN base and Fn layers, and layers 2 and 3 are the MAC base and Fn layers.
- **Free flash space:** 16.9 KB (`default`, store at `0xEA00–0xEDFF`); 4.8 KB (`via`, store at `0xDE00–0xEDFF`).
- **Base layer:** 98-key ANSI layout (`LAYOUT_1800_ansi`) and the knob at the top right.
- **Mode switch:** **OFF** selects wired USB mode, **2.4G** connects to the USB receiver, and **BT** connects to the host on the selected Bluetooth channel (BT1–BT3, advertising as "K686 Eisa Pro BT5.0" for Bluetooth LE and "K686 Eisa Pro BT3.0" for classic Bluetooth). In **2.4G** and **BT** modes, the USB port is used only for charging.
- **MAC/WIN switch:** At **WIN**, F1–F12 send F1–F12, and Fn+F1–F12 send the functions on the keycaps. At **MAC**, F1–F12 send the Mac functions, Fn+F1–F12 send F1–F12, and Left Win, Left Alt, Right Alt, and Right Ctrl send Option, Command, Right Command, and Right Option. At MAC the keyboard also turns Win Lock off.
- **Mac functions (F1–F12 at MAC):** Screen brightness down (`F1`), screen brightness up (`F2`), Ctrl+Up (`F3`), Voice Command (`F4`, consumer usage `0xCF`), F11 (`F5`), Command+Space (`F6`), Previous (`F7`), Play/Pause (`F8`), Next (`F9`), Mute (`F10`), Volume Down (`F11`), Volume Up (`F12`).
- **Fn layer:**
    - **Fn+F1–F12 (WIN):** Screen brightness down (`F1`), screen brightness up (`F2`), Alt+Tab (`F3`), Win+H (`F4`), Win+D (`F5`), Search (`F6`), Previous (`F7`), Play/Pause (`F8`), Next (`F9`), Mute (`F10`), Volume Down (`F11`), and Volume Up (`F12`). For Alt+Tab, Alt stays held until you release Fn, so each press of `F3` moves to the next window. Win+H and Win+D still work when Win Lock is on.
    - **Fn+P / [ / ] / ; / ':** Home, End, Scroll Lock, Print Screen, and Pause.
    - **Fn+Esc** (bootloader), **Fn+Win** (Win Lock, WIN only), **Fn+Ctrl+Backspace** (clear saved settings and Bluetooth pairings), **Fn+knob press** (knob mode), and the key lighting controls below.
    - **Fn+1–3 (BT mode):** Tap to select Bluetooth channel 1–3; hold for 3 seconds to start pairing on that channel.
    - **Fn+4 (2.4G mode):** Tap to connect to the receiver; hold for 3 seconds to pair a receiver.
    - **Fn+Del (2.4G and BT modes):** Hold to show the battery level on the number row (see [Battery and Sleep](#battery-and-sleep)).
- **Indicators:** Num Lock and Caps Lock light white. With USB power, the battery LED is red while charging and green otherwise. On battery power in **2.4G** and **BT** modes, its color indicates the battery level (see [Battery and Sleep](#battery-and-sleep)). The mode LED is off in **OFF** mode, white in **2.4G** mode, and blue, red, or green for BT1–BT3; it blinks rapidly while pairing, blinks slowly while connecting, and stays solid once connected.

See [Using the Keyboard](../../../readme.md#using-the-keyboard) for VIA setup, backing up and restoring code flash settings (`--settings`), and the full list of key lighting modes.

### Key Lighting Shortcuts

| Setting    | Next Step        | Previous Step     |
| ---------- | ---------------- | ----------------- |
| Mode       | **Fn+Ins**       | **Fn+Shift+Ins**  |
| Color      | **Fn+PgUp**      | **Fn+Shift+PgUp** |
| Saturation | **Fn+PgDn**      | **Fn+Shift+PgDn** |
| Brightness | **Fn+Up**        | **Fn+Down**       |
| Speed      | **Fn+Right**     | **Fn+Left**       |
| On / Off   | **Fn+Backspace** |                   |

### Knob

**Fn+knob press** switches the knob between volume mode and brightness mode. The keyboard saves the mode with the lighting settings.

| Action | Volume Mode (default) | Brightness Mode                   |
| ------ | --------------------- | --------------------------------- |
| Turn   | Volume down / up      | Key lighting brightness down / up |
| Press  | Mute                  | Key lighting on / off             |

## Battery and Sleep

Battery monitoring and idle sleep apply only in **2.4G** and **BT** modes on battery power. On USB power, the keyboard stays awake, and the battery level is unavailable because the radio's reading does not reflect the actual charge.

- **Battery level:** Hold **Fn+Del** to show the battery level on the number row, temporarily overriding the key lighting. **Backtick (\`)** represents 0%, **1** is 10%, **2** is 20%, ..., and **0** is 100%, transitioning from red to green. Each key is fully lit when the battery is at or above that key's percentage, and the key after the last fully lit one scales in brightness to show progress toward the next 10%. For example, at 87%, **Backtick (\`)** through **8** are fully lit, **9** is at 70% brightness, and **0** is off. The battery indicator uses the same color scheme, showing the color of the last lit key (**9** in the example above). The keyboard also reports the battery level to the radio so Bluetooth hosts can display it.
- **Low battery:** Below 30%, key lighting turns off and the battery LED blinks red on each key press. If the battery stays below 10% for 2 seconds, all LEDs turn off and the keyboard goes to sleep; pressing a key only wakes it for 1.6 seconds before it goes back to sleep. Normal operation resumes once the battery reaches 40% or USB power is connected.
- **Idle sleep:** After 3 minutes without a key press or knob turn, the LEDs turn off and the keyboard goes to sleep. Pressing any key (including the knob) or connecting USB power wakes it; turning the knob does not. To change the timeout, define `WIRELESS_IDLE_SLEEP_MS` in your keymap's `config.h`.

## Board-Specific Limitations

In addition to the general [8051 platform limitations](../../../readme.md#known-limitations):

- **Tap and one-shot keys:** Disabled in all K686 Pro keymaps (`NO_ACTION_TAPPING` and `NO_ACTION_ONESHOT` in `config.h`) to save flash space.
- **NKRO keycode range:** The K686 Pro's NKRO report uses a 14-byte bitmap (`NKRO_REPORT_BITS = 14`) to fit the shared 16-byte USB endpoint, covering usages up to `F20`. Keycodes above `F20` (such as `F21–F24` and international/language keys) are only sent when NKRO is off.
- **No debug console:** `print` and the QMK console are unavailable (`NO_PRINT`).

## Hardware

- **MCU:** Sinowealth SH68F90A at 24 MHz, 64 KB code flash in 512-byte sectors, 4 KB xRAM (stock firmware `bcdDevice` `0x2005`).
- **Key matrix:** 19 rows × 6 columns. The PWM0 interrupt handler ([led_pwm.c](../common-sh68f90/led_pwm.c)) drives the rows `P6.0–P6.7, P5.0–P5.2, P5.7, P4.0, P4.2, P4.3, P4.5, P4.6, P7.4, P0.5` low one at a time and reads the columns `P7.0–P7.3, P5.3, P5.4`, which are inputs with pull-ups. Esc is at `(P6.0, P7.0)`, and the knob press is the key at `(P0.5, P7.0)`.
- **LEDs:** An LED matrix with the key matrix rows as its columns and one PWM channel per color. LED rows 0 and 1 are on `P1.0–P1.5`, rows 2 and 3 on `P2.0–P2.5`, row 4 on `P3.3–P3.5`, and row 5 on `P3.0–P3.2`. Num Lock and Caps Lock are on the red and blue channels of the LED position at matrix row 14, column 0. The battery LED is at matrix row 11, column 4, and the mode LED at row 11, column 5.
- **Knob and switches (inputs with pull-ups):** knob on `P0.3` and `P4.1`, MAC/WIN switch on `P0.4` (low at MAC), and mode switch on `P0.6` and `P0.7`.
- **Power and radio:** `P4.4` is high with USB power, and `P7.7` is low while the battery charges. The radio chip communicates over UART on `P5.5` (TXD) and `P5.6` (RXD); the MCU drives `P0.2` low while sending a frame, and the radio drives `P4.7` low while sending a frame. The MCU does not measure the battery directly; instead, the radio reports battery readings in its status frames.
