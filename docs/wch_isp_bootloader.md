# WCH ISP Bootloader (CH555 Keyboards)

CH555-family microcontrollers (Evision VS11K28A and VS11K33A) come with a factory WCH ISP bootloader at `0xF400`, sitting above the application and data flash regions. All supported CH555 keyboards flash QMK through this bootloader. While stock firmware puts the Evision bootloader at `0x0000–0x27FF` and the application at `0x2800`, QMK starts right at `0x0000` in place of both, giving it an extra 10 KB of code flash.

## Requirements

Before your first flash, keep a few things in mind:

- **Linux and Windows only:** macOS is not supported. On Windows, the WCH bootloader isn't a HID device, so `util/wch_isp.py` and `util/evision_wch_switch.py` need the libusb-win32 driver. Installing it is a one-time step that requires administrator privileges (see below).
- **Overwrites the stock Evision bootloader:** Flashing an image linked at `0x0000` erases the Evision bootloader at `0x0000–0x27FF`. Restoring the stock bootloader and firmware requires the full 64 KB flash dump saved before switching.
- **Some chips verify the image with a checker (experimental):** On some CH555-family chips, the WCH bootloader can't read flash back for verification after a software jump. `util/wch_isp.py` detects this and writes the image without its first page, together with a small checker program (`util/wch_isp_checker`) in unused flash at `0xEE80–0xEFFF`. After a reset, the checker computes the CRC-32 of the flash. If the CRC is correct, it writes the first page, erases itself, and starts the firmware, so no replug is needed and the flash holds the same bytes as after a normal flash. If the checker finds an error or the image leaves no room for it, the script erases the flash and asks you to unplug and reconnect the keyboard so it boots straight into the bootloader, then writes and verifies the image. `--replug` always uses that method. The MCU part number alone is not enough to determine whether a keyboard is affected: a K580RGB (VS11K33A) and a K552RGB-2 (VS11K28A) are affected while a K556RGB (VS11K28A) and a K582RGB (VS11K28A) are not. The checker has been tested on the K552RGB-2 only.
- **Tested hardware:** Switching to the WCH bootloader and restoring stock firmware have been tested on the K556RGB, K580RGB, and K582RGB.
- **Second keyboard required:** Keep a spare keyboard plugged in, as your target keyboard cannot type while in the bootloader.

Before running the scripts:

- **Linux:** Install the WCH ISP udev rule:
    ```sh
    sudo cp util/udev/70-wch-isp.rules /etc/udev/rules.d/
    sudo udevadm control --reload && sudo udevadm trigger
    ```
- **Windows:** There's no built-in driver for the WCH bootloader (`4348:55e0`). Install libusb-win32 with Zadig (requires administrator privileges).
    - **[Zadig](https://zadig.akeo.ie/):** Open Zadig and go to **Device -> Create New Device**. Enter a name like `WCH ISP Bootloader` and the USB ID `4348` `55E0`, select **libusb-win32**, and click **Install Driver**.

      ![Zadig showing the WCH bootloader name and USB ID with libusb-win32 selected](wch_isp_zadig_create.png)

      If the switch script (section 2) stops at step 4 because the driver is missing, the keyboard is already in the WCH bootloader from step 3. Leave it as is, open Zadig, and go to **Options -> List All Devices**. Find the device with USB ID `4348 55E0` (the bootloader may not have a product string in the dropdown), select **libusb-win32**, click **Install Driver**, and re-run the same command.

    - **If you previously installed WinUSB:** Since Dec 20, 2026, the scripts only work with libusb-win32. WinUSB can't start the WCH bootloader on some USB ports (Device Manager shows "This device cannot start. (Code 10)"). Replacing the WinUSB driver with libusb-win32 is easy in Zadig: restart your keyboard to the WCH bootloader (e.g., Fn+Esc), open Zadig, and go to **Options -> List All Devices**. Pick the device with USB ID `4348 55E0`, choose **libusb-win32**, and click **Replace Driver**. Windows tracks the driver per USB port for this bootloader, so if the scripts report WinUSB on another port, replace it there too.

## 1. Build QMK

Every CH555 keymap builds for the WCH bootloader (`"bootloader": "wch-isp"` in `keyboard.json`). The application region spans `0x0000–0xEFFF`, with `via` and `macro` keymaps reserving `0xDF80–0xEFFF` for their code-flash EEPROM store.

```sh
# Replace k580 with your keyboard directory (k551, k552, k556, k580, k582, or k589)
qmk compile -kb redragon/k580 -km via
```

The build validates the output image with `util/wch_isp.py check`.

## 2. Switch from the Evision Bootloader to WCH ISP

While the keyboard is running its **stock firmware**, run `util/evision_wch_switch.py`:

```sh
# Replace k580 with your keyboard's name
python3 -I util/evision_wch_switch.py redragon_k580_via.bin k580_stock.bin
```

The script performs four steps automatically:

1. Dumps a verified 64 KB backup of the entire flash (including the Evision bootloader) to `k580_stock.bin` using `util/evision_dump.py`. If `k580_stock.bin` already exists (for example, from Step 1 of the [Getting Started guide](../readme.md#getting-started)), the script skips the dump and uses the existing file. **Keep this file safe. It is the only copy of your keyboard's Evision bootloader.**
2. Reboots the keyboard from stock firmware into the Evision bootloader.
3. Flashes a small stepping-stone binary (`util/evision_wch_stone.bin`) through the Evision bootloader to jump into the WCH bootloader at `0xF400` with `P1.5` pulled low.
4. Flashes `redragon_k580_via.bin` through the WCH bootloader (`4348:55e0`) via `util/wch_isp.py` (prompting for a USB replug if required by the chip).

If any step is interrupted, re-run the exact same command. As long as `k580_stock.bin` exists from the first run, the script detects whether the keyboard is currently in stock firmware, the Evision bootloader, or the WCH bootloader and resumes from that point.

If your keyboard is already running a QMK image that enters the Evision bootloader (`0c45:7687`) on **Fn+Esc**, press **Fn+Esc** and run the same command with your previously dumped stock backup. If you don't have a backup of stock, replace `k580_stock.bin` with `--no-backup` to skip step 1, though you won't be able to restore the Evision bootloader or stock firmware afterwards.

## 3. Flash Subsequent Updates

Once the keyboard is running a `wch-isp` build, press **Fn+Esc** (or hold **Esc** while plugging it in) to jump straight into the WCH bootloader (`4348:55e0`). Flash updates with `qmk flash` or `util/wch_isp.py`:

```sh
qmk flash -kb redragon/k580 -km via
# Or, without the QMK CLI:
python3 -I util/wch_isp.py flash redragon_k580_via.bin --wait
```

Both commands wait for the bootloader, so you can run the command first and then press **Fn+Esc** (**Ctrl-C** cancels). If a flash is interrupted after the erase step, the first page of flash stays erased (`00 00`), so the chip boots straight into the WCH bootloader on every plug-in until a flash succeeds.

## 4. Restore the Evision Bootloader and Stock Firmware

To return to the original Evision bootloader and stock firmware, enter the WCH bootloader (**Fn+Esc**) and flash the full 64 KB dump created during step 2:

```sh
python3 -I util/wch_isp.py flash k580_stock.bin
```

This restores `0x0000–0xEFFF` (the Evision bootloader, the boot marker at `0x27C0`, and the stock firmware). Data flash (`0xF000–0xF3FF`) is not touched; press **Fn+Ctrl+Backspace** in QMK before restoring if you want to clear QMK's saved lighting settings first.
