# Redragon K556RGB Devarajas

Full-size ANSI mechanical keyboard (Devarajas RGB). Only K556RGB and K556 SE revisions using the Evision VS11K28A microcontroller (WCH CH555 family) with stock USB ID `320f:5000` are supported; other revisions that may exist with a Sonix MCU are not supported.

- **Keyboard Maintainer:** [mdmower](https://github.com/mdmower)
- **Hardware Supported:** Redragon K556RGB and K556 SE with Evision VS11K28A MCU (stock `320f:5000`, QMK `5244:0556`)
- **Status:** Tested on Linux

Before flashing for the first time, follow the [Getting Started guide](../../../readme.md#getting-started) to verify compatibility and back up your stock firmware:

```sh
# Build the default keymap (or pass -km via for the VIA keymap)
qmk compile -kb redragon/k556 -km default

# First flash from stock firmware (replaces the Evision bootloader with the WCH bootloader)
python -I util/evision_wch_switch.py redragon_k556_default.bin k556_stock.bin

# Subsequent flashes (press Fn+Esc when the build finishes)
qmk flash -kb redragon/k556 -km default
```

## Bootloader

If QMK is installed, you can enter the WCH bootloader (`4348:55e0`) in either of two ways:

- **Keymap shortcut:** Press **Fn+Esc** (`QK_BOOT`) while QMK is running
- **Plug-in Esc:** Hold **Esc** while plugging in the keyboard

If you are still on stock firmware, your first flash with `util/evision_wch_switch.py` takes you through the Evision bootloader (`0c45:7687`) to the WCH bootloader; see [WCH ISP Bootloader](../../../docs/wch_isp_bootloader.md).

## Keymaps and Lighting

- **Keymaps:** `default` and `via` ([redragon_k556_via.json](keymaps/via/redragon_k556_via.json), ~1330 bytes available for macros).
- **Free flash space:** 27.5 KB (`default`), 13.5 KB (`via`, store at `0xDF80`).
- **Base layer:** Standard ANSI full-size layout (`LAYOUT_fullsize_ansi`).
- **Fn layer:**
    - **Fn+F1–F12:** Media Player (`F1`), Volume Down (`F2`), Volume Up (`F3`), Mute (`F4`), Stop (`F5`), Previous (`F6`), Play/Pause (`F7`), Next (`F8`), Mail (`F9`), Browser Home (`F10`), Calculator (`F11`), Search (`F12`).
    - **Fn+Esc** (bootloader), **Fn+Win** (Win Lock), **Fn+Ctrl+Backspace** (clear saved settings), and **Fn+Ins/Home/PgUp/Del/End/PgDn** (RGB lighting controls).

See [Using the Keyboard](../../../readme.md#using-the-keyboard) for VIA setup, settings persistence, and the full list of lighting shortcuts and modes.

## Hardware

From static analysis of stock firmware V0101 (32 MHz):

- **Key matrix:** 7 rows × 16 columns (`P4.0–P4.6` × `P0.0–P0.7, P3.0–P3.7`), scanned in the CH555 LED DMA interrupt ([led_dma.c](../common-ch555/led_dma.c)). The numpad is wired in row 6 except Numpad 1 at `(4, 15)`. The stock key table also includes ISO, ABNT2, and JIS positions (`(4, 1)`, `(3, 12)`, `(4, 12)`, `(7, 15)`, and JIS keys in rows 5 and 7); only ANSI is defined here.
- **LEDs:** CH555 LED controller with RGB rows on `P4`, `P2`, `P1` and common lines on `P0`, `P3` shared with the key matrix (LED row `n` on common line `c` drives the key at matrix row `n`, column `c`). The PCB swaps the red and green channels relative to the controller outputs, which `LED_DMA_SWAP_RED_GREEN` in `config.h` corrects for the key colors.
- **Indicators:** Num Lock (COM 8, red), Caps Lock (COM 9, red), and Scroll Lock (COM 9, blue) on LED row 7 above the numpad; they remain active even when key backlighting is off. There is no Win Lock LED. Nothing is connected on `P5` or `P7`.
