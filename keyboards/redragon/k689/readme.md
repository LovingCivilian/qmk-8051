# Redragon K689-RGB Wyvern

The K689-RGB is a full-size wired ANSI mechanical keyboard with four extra shortcut keys above the numpad, built on a Sinowealth SH68F90A microcontroller. Only the wired version is supported here. If you have the wireless K689-RGB-PRO, use [k689_pro](../k689_pro/) instead; other wireless K689 models aren't supported. The stock USB ID (`258a:010c`) is shared with other keyboards, including the K689-RGB-PRO, so check the label on the back to make sure your model number starts with **K689** and ends with **-RGB** (for example, `K689WBB-RGB`).

- **Keyboard Maintainer:** [mdmower](https://github.com/mdmower)
- **Hardware Supported:** Wired Redragon K689-RGB with a Sinowealth SH68F90A MCU (stock USB ID `258a:010c`, QMK `5244:0689`)
- **Status:** Tested on Linux

Before flashing for the first time, follow the [Prerequisites](../../../readme.md#prerequisites) and [Getting Started](../../../readme.md#getting-started) sections in the top-level README to install the Sinowealth ISP udev rule (on Linux) and back up your stock firmware:

```sh
# Build and flash the default keymap (or pass -km via for the VIA keymap); reboots into the ISP bootloader automatically
qmk flash -kb redragon/k689 -km default
```

## Bootloader

Enter the Sinowealth ISP bootloader (`0603:1020`) in one of three ways:

- **Automatic via script:** Run `util/sinowealth_flash.py` with `backup` or `flash` (works from both stock firmware and QMK)
- **Keymap shortcut:** Press **Fn+Esc** (`QK_BOOT`) while QMK is running
- **Plug-in reset:** Hold **Esc** while plugging in the keyboard (QMK only)

## Keymaps and Lighting

- **Keymaps:** `default` and `via` ([redragon_k689_via.json](keymaps/via/redragon_k689_via.json), ~1230 bytes available for macros).
- **Free flash space:** 23.2 KB (`default`, store at `0xEA00–0xEDFF`), 11.9 KB (`via`, store at `0xDE00–0xEDFF`).
- **Base layer:** Full-size ANSI layout (`LAYOUT_fullsize_ansi`) plus four dedicated keys above the numpad: **Mute**, **Calculator**, **Lock Screen** (`Win+L`), and **Show Desktop** (`Win+D`). Lock Screen and Show Desktop remain active even when Win Lock is enabled.
- **Fn layer:**
    - **Fn+F1 / Fn+F2:** Decrease / increase key lighting brightness.
    - **Fn+F3–F12:** Mail (`F3`), Calculator (`F4`), My Computer (`F5`), Media Player (`F6`), Previous (`F7`), Play/Pause (`F8`), Next (`F9`), Mute (`F10`), Volume Down (`F11`), Volume Up (`F12`).
    - **Fn+Esc** (bootloader), **Fn+Win** (Win Lock), **Fn+Ctrl+Backspace** (clear saved settings), and **Fn+Ins/Home/PgUp/Del/End/PgDn** (key lighting controls).
- **Indicators:** Num Lock, Caps Lock, Scroll Lock, and Win Lock LEDs sit between the arrow keys and the numpad.

See [Using the Keyboard](../../../readme.md#using-the-keyboard) for VIA setup, backing up and restoring code flash settings (`--settings`), key lighting shortcuts, and the full list of lighting modes.

## Board-Specific Limitations

In addition to the general [8051 platform limitations](../../../readme.md#known-limitations):

- **NKRO keycode range:** The K689's NKRO report uses a 14-byte bitmap (`NKRO_REPORT_BITS = 14`) to fit the shared 16-byte USB endpoint, covering usages up to `F20`. Keycodes above `F20` (such as `F21–F24` and international/language keys) are sent only when NKRO is turned off.
- **No debug console:** `print` and the QMK console are unavailable (`NO_PRINT`).

## Hardware

- **MCU:** Sinowealth SH68F90A at 24 MHz, 64 KB code flash in 512-byte sectors (rated for 10,000 erase cycles per sector), 4 KB xRAM (stock firmware `bcdDevice` `0x2001`).
- **Key matrix:** 21 rows × 6 columns (`P6.0–P6.7, P5.0–P5.2, P5.7, P4.0, P4.2, P4.3, P4.5, P4.6, P7.4, P0.5–P0.7` driven low one at a time × `P7.0–P7.3, P5.3, P5.4` inputs with pull-ups), scanned in the PWM0 interrupt ([led_pwm.c](../common-sh68f90/led_pwm.c)). Esc is at `(P6.0, P7.0)`.
- **LEDs:** PWM-driven matrix sharing the key matrix row strobes as LED columns. The 6 key rows use RGB PWM channels on `P1.0–P1.5`, `P2.0–P2.5`, and `P3.0–P3.5`.
- **Indicators (LED matrix):** Num Lock (red, `P2.3`), Caps Lock (green, `P2.4`), and Scroll Lock (blue, `P2.5`) on strobe `P4.3` (matrix row 14, column 3); Win Lock (blue, `P2.5`) on strobe `P4.5` (matrix row 15, column 3).
