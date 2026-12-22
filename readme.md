# QMK for 8051 Keyboards

This is an unofficial fork of [QMK](https://github.com/qmk/qmk_firmware) targeting keyboards built around 8051 microcontrollers, compiled with [SDCC](https://sdcc.sourceforge.net/). It currently supports Redragon keyboards using Evision MCUs from the WCH CH555 family (VS11K28A and VS11K33A) or the Sinowealth SH68F90A, including 2.4 GHz and Bluetooth modes on wireless models.

_Use this software at your own risk. Flashing custom firmware can render your hardware inoperable if interrupted or used on an incompatible device._

## Supported Keyboards

| Keyboard                                                         | Target              | MCU                 | Stock USB ID | QMK USB ID  | Status                         |
| ---------------------------------------------------------------- | ------------------- | ------------------- | ------------ | ----------- | ------------------------------ |
| [Redragon K551RGB-1 Mitra](keyboards/redragon/k551/)             | `redragon/k551`     | Evision VS11K28A    | `320f:5000`  | `5244:0551` | Untested                       |
| [Redragon K552RGB-2 Kumara](keyboards/redragon/k552/)            | `redragon/k552`     | Evision VS11K28A    | `320f:5000`  | `5244:0552` | Tested on Windows 11           |
| [Redragon K556RGB Devarajas](keyboards/redragon/k556/)           | `redragon/k556`     | Evision VS11K28A    | `320f:5000`  | `5244:0556` | Tested on Linux                |
| [Redragon K580RGB Vata](keyboards/redragon/k580/)                | `redragon/k580`     | Evision VS11K33A    | `320f:5000`  | `5244:0580` | Tested on Linux and Windows 11 |
| [Redragon K582RGB Surara](keyboards/redragon/k582/)              | `redragon/k582`     | Evision VS11K28A    | `320f:5000`  | `5244:0582` | Tested on Linux and Windows 11 |
| [Redragon K589RGB Shrapnel](keyboards/redragon/k589/)            | `redragon/k589`     | Evision VS11K28A    | `320f:5000`  | `5244:0589` | Untested                       |
| [Redragon K668-RGB Trundle](keyboards/redragon/k668/)            | `redragon/k668`     | Sinowealth SH68F90A | `258a:0049`  | `5244:0668` | Tested on Linux and Windows 11 |
| [Redragon K686-RGB-PRO Eisa](keyboards/redragon/k686_pro/)       | `redragon/k686_pro` | Sinowealth SH68F90A | `258a:010c`  | `5244:1686` | Tested on Linux and Windows 11 |
| [Redragon K689-RGB Wyvern](keyboards/redragon/k689/)             | `redragon/k689`     | Sinowealth SH68F90A | `258a:010c`  | `5244:0689` | Tested on Linux                |
| [Redragon K689-RGB-PRO Wyvern](keyboards/redragon/k689_pro/)     | `redragon/k689_pro` | Sinowealth SH68F90A | `258a:010c`  | `5244:1689` | Tested on Linux                |
| [Redragon K761-RGB-PRO Wyvern LCD](keyboards/redragon/k761_pro/) | `redragon/k761_pro` | Sinowealth SH68F90A | `258a:019d`  | `5244:1761` | Tested on Linux                |

Many Redragon keyboards come in multiple hardware revisions, such as wireless variants or boards with Sonix ARM MCUs. **Your keyboard is only supported if both its model number and stock USB VID:PID match the table above.** The model number on the label can have extra letters before `-RGB` (for example, `K689WBB-RGB` is a K689-RGB). See each keyboard's directory for its keymaps, shortcuts, and hardware notes.

## Download

Prebuilt firmware for every supported keyboard is on the [releases page](https://github.com/mdmower/qmk-8051/releases). A release only includes keyboards that changed, so look for the newest one with a zip for your keyboard. The zip has everything you need to back up your keyboard, flash QMK, and set up VIA, so you can skip setting up the build environment and cloning this repository in [Prerequisites](#prerequisites).

Unzip the file, open a terminal in that folder, and follow [Getting Started](#getting-started) (skipping step 2). Flash the `via` firmware to remap keys in your browser, or the `default` firmware for the standard layout.

## Prerequisites

- **Python 3 on Linux or Windows** to run the backup and flash scripts (which use only the Python standard library; macOS is not supported).
    - **Linux:** Install the udev rules so your user can access the keyboard's `hidraw` and USB device nodes, and confirm your user is in the `plugdev` group (view current groups with `groups`):
        ```sh
        sudo cp util/udev/70-redragon.rules /etc/udev/rules.d/
        # Additionally, for CH555 keyboards:
        sudo cp util/udev/70-wch-isp.rules /etc/udev/rules.d/
        # Additionally, for Sinowealth SH68F90A keyboards:
        sudo cp util/udev/70-sinowealth-isp.rules /etc/udev/rules.d/
        sudo udevadm control --reload && sudo udevadm trigger
        ```
    - **Windows:** Install Python from [python.org](https://www.python.org/downloads/windows/) or the Microsoft Store. You do not need extra drivers for the Evision or Sinowealth bootloaders. CH555 keyboards use the WCH ISP bootloader for QMK and need the libusb-win32 driver; see [WCH ISP Bootloader](docs/wch_isp_bootloader.md). If you use Windows on ARM with a CH555 keyboard, you should use the ARM64 build of Python from python.org, because the libusb-win32 driver only installs an ARM64 `libusb0.dll`. Windows Smart App Control can block unsigned Python builds (such as those installed via `uv`) from loading required DLLs. Close any running Redragon software before backing up or flashing, and run commands in PowerShell.
- **A build environment** (Linux, WSL, or Docker) and a clone of this repository. See [Build Environment](#build-environment) for setup instructions.
- **A second keyboard** connected to your computer when flashing. Once the flash process erases the firmware (or enters the Evision bootloader on CH555 keyboards), the target keyboard cannot type until a firmware image is flashed.

## Build Environment

On Linux, build locally with the QMK CLI and a patched SDCC release, or use Docker. On Windows, build in WSL (using the Linux steps) or in Docker.

### Linux

1. Install the QMK CLI if you don't already have it (see [QMK's setup guide](https://docs.qmk.fm/newbs_getting_started)):
    ```sh
    curl -fsSL https://install.qmk.fm | sh
    ```
2. Clone this repository and its submodules with `qmk setup`. If you also use upstream QMK, say no when it asks to set this clone as your default QMK home; running `qmk` from inside `~/qmk-8051` will use this clone automatically.
    ```sh
    qmk setup mdmower/qmk-8051 -b mcs51 -H ~/qmk-8051
    ```
3. Install required packages and then install the patched SDCC release from [mdmower/sdcc](https://github.com/mdmower/sdcc) (which fixes SDCC bugs that QMK triggers):
    ```sh
    # Debian/Ubuntu
    sudo apt install binutils clang llvm make python3

    cd ~/qmk-8051
    python3 -I util/mcs51_sdcc_install.py
    ```
    The script verifies the download's SHA-256 checksum and installs SDCC to `~/.local/sdcc-<version>`, or you can override the base path `~/.local` by passing `--prefix <path>`. If that version isn't first on your `PATH`, it will print the line to add to your shell startup file.

### WSL

Follow the Linux steps inside a WSL terminal. Because WSL cannot access the keyboard directly, run the backup and flash commands from PowerShell using a Windows clone of this repository, and pass the path to the firmware you built in WSL (for example, `\\wsl.localhost\Ubuntu\home\<user>\qmk-8051\redragon_k580_default.bin`).

### Docker

If you'd rather not install the toolchain locally, `util/mcs51_build.py` builds firmware inside a Docker container. All you need is Docker (or Docker Desktop on Windows) and a clone of this repository with the `lib/lufa` submodule:

```sh
git clone --recurse-submodules https://github.com/mdmower/qmk-8051.git
# Or, in an existing clone:
git submodule update --init lib/lufa
```

## Getting Started

Run all commands from the root of this repository. On Linux, use `python3` if `python` is not aliased to Python 3.

In the examples below, replace `k580` / `5244:0580` (for CH555 keyboards) or `k668` / `5244:0668` (for SH68F90A keyboards) with your keyboard's name and QMK USB ID from the [Supported Keyboards](#supported-keyboards) table.

### 1. Verify and Back Up Stock Firmware

Always back up your factory firmware before flashing QMK for the first time.

#### CH555 keyboards (`k551`, `k552`, `k556`, `k580`, `k582`, `k589`)

Make sure the keyboard shows up with stock firmware (`status` reports `app`), then dump the full 64 KB flash:

```sh
python -I util/evision_flash.py status
python -I util/evision_dump.py --out k580_stock.bin
```

`evision_dump.py` reads the flash twice while the stock firmware is running and saves `k580_stock.bin` only if both reads match. It also checks that the boot marker `AA 55 33 CC` is present at `0x27C0`. **If the boot marker is not at `0x27C0`, stop here—your keyboard uses a different flash layout and is not compatible with this fork.**

Keep `k580_stock.bin` somewhere safe. The first flash overwrites your keyboard's Evision bootloader, so this dump is your only copy of it and your only way back to stock firmware. On some units, `0xF400–0xFBFF` (part of the WCH factory bootloader area) reads back as zeros; that is normal and will not prevent you from restoring stock firmware.

#### SH68F90A keyboards (`k668`, `k686_pro`, `k689`, `k689_pro`, `k761_pro`)

On wireless models, set the switch to wired mode (labeled OFF on some models) before backing up, flashing, or restoring firmware; both stock firmware and QMK disable USB in wireless modes.

Check that the keyboard is detected (`status` reports `stock firmware`, `ISP bootloader`, or `QMK`) and back up the full 64 KB flash:

```sh
python -I util/sinowealth_flash.py status
python -I util/sinowealth_flash.py backup k668_stock.bin
```

The script reboots the keyboard into the Sinowealth ISP bootloader, reads the flash twice, saves `k668_stock.bin` if both reads match, and restarts the stock firmware. No separate extract step is needed.

### 2. Build QMK

Build with `qmk compile`:

```sh
# Build the default keymap (uses the MCU chip ID as the USB serial number)
qmk compile -kb redragon/k580 -km default

# Or build the VIA keymap (optionally specifying the serial number from your keyboard's label)
qmk compile -kb redragon/k580 -km via -e SERIAL_NUMBER=RDK580RGB00000000000
```

If you're building with Docker, use `util/mcs51_build.py` instead (the first run builds the container image, which takes a few minutes):

```sh
python -I util/mcs51_build.py redragon/k580
python -I util/mcs51_build.py redragon/k580 via --serial RDK580RGB00000000000
```

Custom serial numbers can be up to 126 characters and use letters, digits, or `. _ : -`. Both commands write the firmware to the repository root as `redragon_<kb>_<keymap>.bin` for CH555 keyboards, or `redragon_<kb>_<keymap>.hex` for SH68F90A keyboards.

### 3. Flash QMK

Several Redragon keyboards share the same stock and bootloader USB IDs, and the stock bootloaders do not verify which model an image was built for. Double-check that you are flashing the image built for your exact keyboard model, and make sure a second keyboard is connected before proceeding.

#### CH555 keyboards

The first flash replaces the Evision bootloader with the WCH bootloader so QMK can use the 10 KB that the Evision bootloader takes up. Make sure you have installed the WCH udev rule or Windows driver first (see [Prerequisites](#prerequisites)). With the keyboard running **stock firmware**, pass your QMK image and the Step 1 backup to `evision_wch_switch.py`:

```sh
python -I util/evision_wch_switch.py redragon_k580_default.bin k580_stock.bin
```

The script starts by checking that `k580_stock.bin` is a 64 KB backup containing the Evision bootloader and its boot marker. It then restarts the keyboard into the Evision bootloader, flashes a small stepping-stone image that boots into the WCH bootloader, and finally flashes QMK through the WCH bootloader. If anything fails along the way, run the same command again and it will pick up where it left off. See [WCH ISP Bootloader](docs/wch_isp_bootloader.md) for details.

If your keyboard is already running a QMK image that enters the Evision bootloader (`0c45:7687`) on **Fn+Esc**, press **Fn+Esc** and run the same command with your previously dumped stock backup. If you don't have a backup of stock, replace `k580_stock.bin` with `--no-backup`, though you won't be able to restore the Evision bootloader or stock firmware afterwards.

If your keyboard is already running **QMK**, build and flash with `qmk flash`. It takes the same options as `qmk compile` in Step 2:

```sh
qmk flash -kb redragon/k580 -km default
```

Once the build finishes, `qmk flash` waits for the WCH bootloader. Put the keyboard into bootloader mode by pressing **Fn+Esc**, or by holding **Esc** while plugging it in (**Ctrl-C** cancels). Before touching flash, the tool validates the image; it then erases and writes `0x0000–0xEFFF`, verifies the write, and waits for the keyboard to reconnect over USB with the image's USB ID.

If a flash gets interrupted, the keyboard boots straight into the WCH bootloader every time you plug it in until a flash succeeds, so just run the command again. On some keyboards (observed on a K580 and K552), the bootloader cannot verify the write, so the tool adds a small checker program that does; if that fails, it asks you to unplug and reconnect the keyboard.

If you are not using the QMK CLI (for example, flashing from PowerShell on Windows or after a Docker build), enter the WCH bootloader and run:

```sh
python -I util/wch_isp.py flash redragon_k580_default.bin
```

Add `--wait` if you want to start the command before entering the bootloader.

#### SH68F90A keyboards

Build and flash with `qmk flash` (using the same options as `qmk compile` in Step 2). This works whether the keyboard is on stock firmware or already running QMK:

```sh
qmk flash -kb redragon/k668 -km default
```

The flash tool reboots the keyboard into the ISP bootloader if needed, verifies the bootloader, erases and writes the application region (`0x0000–0xEFFF`), reads it back to verify, and restarts the keyboard. If a flash fails after the erase step, the keyboard stays in the ISP bootloader across replugs, so you can just run the command again.

If you are not using the QMK CLI (for example, flashing from PowerShell on Windows or after a Docker build), run:

```sh
python -I util/sinowealth_flash.py flash redragon_k668_default.hex
```

### Restoring Stock Firmware

#### CH555 keyboards

Enter the WCH bootloader (**Fn+Esc** in QMK) and flash the full 64 KB dump you saved in Step 1:

```sh
python -I util/wch_isp.py flash k580_stock.bin
```

The script writes `0x0000–0xEFFF` from the dump, restoring the Evision bootloader, its boot marker, and the stock firmware.

_Tip: QMK stores lighting settings in the CH555 data flash (`0xF000–0xF3FF`), which stock firmware does not use and flashing does not erase. Press **Fn+Ctrl+Backspace** before restoring stock firmware if you want to clear data flash first._

#### SH68F90A keyboards

Flash the 64 KB backup file from Step 1:

```sh
python -I util/sinowealth_flash.py flash k668_stock.bin
```

The script writes and verifies the firmware region (`0x0000–0xEFFF`) and restarts the stock firmware.

## Using the Keyboard

### Common Shortcuts

All supported keyboards provide the following `Fn` layer shortcuts in their default layouts:

| Shortcut              | Action                                                                                         |
| --------------------- | ---------------------------------------------------------------------------------------------- |
| **Fn+Esc**            | Enter the bootloader (`QK_BOOT`)                                                               |
| **Fn+Win**            | Toggle Win Lock (disables the Windows/GUI key)                                                 |
| **Fn+Ctrl+Backspace** | Clear all saved settings and restart the keyboard (`EE_CLR`)                                   |
| **Fn+F1–F12**         | Media and application shortcuts matching the stock keycap legends (see each keyboard's README) |

In VIA builds, mapping `EE_CLR` to a key also requires holding **Ctrl** when pressing that key to prevent accidental resets.

### Keymaps (`default` and `via`)

Every supported keyboard includes a `default` keymap and a `via` keymap with the same base layout, `Fn` layer, and lighting controls:

- **`default`:** Keymap changes require editing the source code, rebuilding, and reflashing.
- **`via`:** Allows live remapping of 3 or 4 layers and macros (~1–1.4 KB macro space) in a WebHID-supported browser such as Chrome or Chromium. Layers start as the `default` keymap, with an extra transparent layer when `default` has only 2 layers.

To configure your keyboard in VIA:

1. Download or build the `via` keymap firmware for your keyboard and flash it.
2. Open [usevia.app](https://usevia.app) in Chrome or Chromium and enable **Show Design tab** in the **Settings** tab.
3. In the **Design** tab, load `redragon_<kb>_via.json` from the zip (or from `keyboards/redragon/<kb>/keymaps/via/` if you built the firmware yourself).
4. In the **Configure** tab, authorize your keyboard.

### Settings Persistence

How settings are stored—and what survives a firmware reflash—depends on the microcontroller:

| Setting Type                         | CH555 (`default`)            | CH555 (`via` / `macro`)      | SH68F90A (`default` / `via`) |
| ------------------------------------ | ---------------------------- | ---------------------------- | ---------------------------- |
| Lighting and board-specific settings | Data flash (survives flash)  | Data flash (survives flash)  | Code flash (erased on flash) |
| QMK settings (`eeconfig`)            | RAM only (lost on power-off) | Code flash (erased on flash) | Code flash (erased on flash) |
| VIA keymaps and macros               | N/A                          | Code flash (erased on flash) | Code flash (erased on flash) |

- **Code flash store:** QMK's two-slot EEPROM store in code flash (~2 KB in `via` and `macro` keymaps; 496 bytes in the SH68F90A `default` keymaps) saves changes 2 seconds after the last edit (the LEDs blink briefly on CH555 boards when saving). The build checks that application code does not overlap the store. Old settings are erased only after the new copy is fully written, so power loss during a save preserves the previous state.
- **Saving layouts before reflashing:** Flashing a new firmware image erases the entire application region in code flash, resetting any VIA customizations or macros stored there. Always export your VIA layout in [usevia.app](https://usevia.app) before flashing a new build, then import it afterward.
- **Backing up code flash settings on SH68F90A:** SH68F90A keyboards also store lighting and Win Lock settings in code flash, and you can carry them over when reflashing the **same keymap**. Wait 2 seconds after your last change so it gets saved, back up the running QMK flash with `python -I util/sinowealth_flash.py backup k668_qmk.bin`, and pass `--settings k668_qmk.bin` to `sinowealth_flash.py flash`. Both the backup and the new image must be for the same keymap; if they differ, the new firmware won't load the settings, a second store can be left behind in flash, and the tool will stop if the store would overlap the code. (QMK's VIA code still resets dynamic keymaps and macros whenever the firmware build date changes, so use VIA's own save/load feature for layouts.)

### Lighting Controls and Modes

All supported keyboards use a custom hardware RGB driver controlled directly from the keyboard (lighting is not configurable through VIA). Lighting adjustments are saved automatically after 3 seconds on CH555 keyboards and after 2 seconds on SH68F90A keyboards. All key, side, and indicator LEDs turn off while the USB host is suspended.

#### Key Lighting Shortcuts

Keyboards with a standard 6-key navigation cluster (**Ins**–**PgDn**) use the shortcuts below; keyboards with a different layout list their lighting shortcuts in their own README.

| Setting    | Next Step   | Previous Step     |
| ---------- | ----------- | ----------------- |
| Mode       | **Fn+Ins**  | **Fn+Shift+Ins**  |
| Color      | **Fn+Home** | **Fn+Shift+Home** |
| Saturation | **Fn+PgUp** | **Fn+Shift+PgUp** |
| Brightness | **Fn+Del**  | **Fn+Shift+Del**  |
| Speed      | **Fn+End**  | **Fn+Shift+End**  |
| On / Off   | **Fn+PgDn** |                   |

#### Key Lighting Modes

| #   | Mode             | Description                                                                  |
| --- | ---------------- | ---------------------------------------------------------------------------- |
| 1   | Static           | Solid single color across all keys                                           |
| 2   | Rainbow          | Static rainbow gradient from left to right                                   |
| 3   | Reversed rainbow | Static rainbow gradient from right to left                                   |
| 4   | Wave (default)   | Animated rainbow wave moving left to right                                   |
| 5   | Reversed wave    | Animated rainbow wave moving right to left                                   |
| 6   | Color cycle      | All keys smoothly cycle through the color spectrum together                  |
| 7   | Breathing        | All keys fade in and out together                                            |
| 8   | Rainbow rows     | Static rainbow with a distinct color per key row                             |
| 9   | Wave rows        | Animated rainbow wave moving top to bottom across rows                       |
| 10  | Chevron          | Animated rainbow chevron (`>`) moving left to right                          |
| 11  | Out-in           | Animated rainbow moving from the left and right edges toward the center      |
| 12  | Raindrops        | Solid base color with random keys shifting to nearby hues                    |
| 13  | Reactive         | Keys light up when pressed and fade out                                      |
| 14  | Heatmap          | Keys light up when pressed, shifting color temperature with typing frequency |

#### Side Lighting Modes (K580 and K668)

Keyboards with side RGB strips (the [K580](keyboards/redragon/k580/) and [K668](keyboards/redragon/k668/)) control their side lighting independently from the key lighting using board-specific `Fn` shortcuts documented in each keyboard's README:

| #   | Mode              | Description                                           |
| --- | ----------------- | ----------------------------------------------------- |
| 1   | Static            | Solid single color across the side strips             |
| 2   | Rainbow (default) | Static rainbow gradient along the strips              |
| 3   | Reversed rainbow  | Static rainbow gradient in the opposite direction     |
| 4   | Wave              | Animated rainbow wave along the strips                |
| 5   | Reversed wave     | Animated rainbow wave in the opposite direction       |
| 6   | Color cycle       | Side strips cycle through the color spectrum together |
| 7   | Breathing         | Side strips fade in and out together                  |

## Known Limitations

- **Disabled QMK features:** Several QMK features are disabled in `config.h` and `rules.mk` to fit 8051 flash and RAM constraints. Enabling additional features may also require `#ifdef __SDCC` adaptations in QMK core files.
- **Unsupported keycodes shown in VIA:** VIA displays keycodes for features that are compiled out of these builds (such as mouse keys, or tap-hold and one-shot keys where disabled). Assigning them in VIA has no effect, except that when tap/one-shot support is disabled, `LT(layer, key)` and `MT(mod, key)` send only their basic keycode, `OSM(mod)` acts as a normal modifier, and `TT(layer)` acts as `TG(layer)`.
- **No QMK `rgb_matrix`:** QMK's `rgb_matrix` subsystem does not compile under SDCC. Keyboards use dedicated 8051 lighting drivers instead.
- **OS support for scripts:** `evision_dump.py`, `evision_flash.py`, `sinowealth_flash.py`, `wch_isp.py`, `evision_wch_switch.py`, and `ch555_store.py` support Linux and Windows only.

## Development

See the [MCS-51 Platform Development Guide](docs/platformdev_mcs51.md) for details on the SDCC compiler wrapper (`platforms/mcs51/sdcc_cc.py`), build options, SDCC language constraints and workarounds, memory layout, and porting to additional 8051 MCUs.

### Flash Layout and Bootloader Safety

#### CH555 Keyboards

| Address Range   | Contents                                                                                                                                                                                                                                                                                                                                                         |
| --------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `0x0000–0xEFFF` | Application firmware (QMK, linked at `0x0000`). The `via` and `macro` keymaps reserve `0xDF80–0xEFFF` for the code-flash EEPROM store. On stock firmware, this range holds the Evision OEM bootloader (USB `0c45:7687`) at `0x0000–0x27FF`, its boot marker at `0x27C0`, and the stock application at `0x2800–0xEFBF`; the first QMK flash overwrites all three. |
| `0xF000–0xF3FF` | 1 KB data flash. QMK stores lighting and board settings here. Flashing does not erase it, and stock firmware does not use it.                                                                                                                                                                                                                                    |
| `0xF400–0xFFFF` | WCH factory ISP bootloader (USB `4348:55e0`). The chip refuses writes to this range. See [WCH ISP Bootloader](docs/wch_isp_bootloader.md).                                                                                                                                                                                                                       |

- **Bootloader entry:** Press **Fn+Esc** in QMK to jump to the WCH bootloader, or hold **Esc** while plugging in the keyboard. QMK checks **Esc** (`P0.0` / `P4.0` on all supported CH555 boards) in `early_hardware_init_pre()`, before C startup initializes variables or any other QMK code runs. That way, you can still reach the bootloader even if later startup code hangs.
- **Interrupted flashes:** `util/wch_isp.py` erases `0x0000–0xEFFF` first and writes the first page (`0x0000–0x003F`) last. While that page is erased, the chip boots straight into the WCH bootloader on every power-up, so you can retry an interrupted flash.
- **Recovery:** Be careful when changing flash-writing or startup code: a single `bCODE_WE` bit unlocks writes to all of code flash (`0x0000–0xEFFF`). If an image hangs before the Esc check, the only way back into the WCH bootloader is to hold pin `P1.5` low while plugging in the keyboard (untested on these keyboards).

#### SH68F90A Keyboards

| Address Range   | Contents                                                                                                                                                                                                                                                                 |
| --------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `0x0000–0xEFFA` | Application firmware (QMK or stock). The bootloader keeps a jump to itself (`LJMP 0xF000`) at `0x0000`. The `default` keymap reserves `0xEA00–0xEDFF` and `via` reserves `0xDE00–0xEDFF` for the code-flash EEPROM store, which holds lighting, board, and QMK settings. |
| `0xEFFB–0xEFFF` | Bootloader start marker (`0x02` at `0xEFFB`) and the application's reset vector (`0xEFFC–0xEFFD`), which the bootloader moves here from `0x0001–0x0002`.                                                                                                                 |
| `0xF000–0xFFFF` | Sinowealth ISP bootloader (USB `0603:1020`). `util/sinowealth_flash.py` never writes to this range.                                                                                                                                                                      |

- **Bootloader entry:** The bootloader does not check any keys on its own. In QMK, press **Fn+Esc** to jump to the bootloader, or hold **Esc** while plugging in the keyboard. QMK checks **Esc** in `early_hardware_init_pre()`, before C startup initializes variables or any other QMK code runs. You can also enter the bootloader from either QMK or stock firmware using `sinowealth_flash.py`, which triggers it via a USB HID feature report.
- **Interrupted flashes:** Flashing erases `0x0000–0xEFFF`, clearing the `0x02` start marker at `0xEFFB`, and writes the marker back only when the flash finishes. Without it, the bootloader will not start the application, so the keyboard stays in bootloader mode across replugs and you can retry an interrupted flash.
- **Recovery:** `sinowealth_flash.py` refuses to flash an image that is missing the jump to the ISP bootloader. Still, if an image hangs before the Esc check, the only recovery is an ICP programmer on the MCU's 4-wire debug port.

### Adding a Redragon Keyboard

- **CH555 keyboards:** Include [keyboards/redragon/common-ch555/redragon_ch555.mk](keyboards/redragon/common-ch555/redragon_ch555.mk) at the top of the keyboard's `rules.mk`. See [keyboards/redragon/k552/](keyboards/redragon/k552/) for a minimal example.
- **SH68F90A keyboards:** Include [keyboards/redragon/common-sh68f90/redragon_sh68f90.mk](keyboards/redragon/common-sh68f90/redragon_sh68f90.mk) at the top of `rules.mk`. See [keyboards/redragon/k668/](keyboards/redragon/k668/) as a reference.

### History and Credits

The original commit history and author attributions are preserved in [mdmower/vial-qmk-8051](https://github.com/mdmower/vial-qmk-8051) (`k580-ch55x` branch). Rebasing onto current QMK `develop` required substantial rework into a cleaner commit series, with `Co-authored-by` trailers crediting the original authors:

- **vuhuycan** ([vuhuycan/qmk-8051](https://github.com/vuhuycan/qmk-8051)): Initial port of `vial-qmk` to the 8051 and SDCC, including the MCS-51 platform layer and CH555 USB stack.
- **TechnoClasher** ([RakeRaven/qmk-8051](https://github.com/RakeRaven/qmk-8051)): Redragon K580 keyboard definition, CH555 platform updates, and fixes for USB, NKRO, and lock indicator LEDs.
- **Glitch752** ([Glitch752/qmk-8051-vs11k28a](https://github.com/Glitch752/qmk-8051-vs11k28a)): Reverse engineering of the Evision OEM bootloader flashing protocol.
- **karstx** ([karstx/sinowisp](https://github.com/karstx/sinowisp), MIT): Documentation and implementation of the Sinowealth ISP bootloader protocol used as the basis for `util/sinowealth_flash.py`.
- **gashtaan** ([gashtaan/sinowealth-8051-dumper](https://github.com/gashtaan/sinowealth-8051-dumper)): Analysis of Sinowealth 8051 ISP bootloaders, including firmware enable/readback commands.
