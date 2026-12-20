#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Replace the Evision bootloader of a CH555 keyboard with WCH's, and flash a QMK image through it.

The Evision bootloader reserves 0x0000-0x27FF for itself and starts firmware at 0x2800. WCH's built-in bootloader at
0xF400 can write all of 0x0000-0xEFFF, giving QMK 10 KB more space. This script walks a keyboard with stock firmware
through the four steps to switch bootloaders, stopping if any step fails:

  1. evision_dump.py reads the full flash into DUMP. Flashing this dump back is the only way to restore the Evision
     bootloader, so the script won't continue without it unless you pass --no-backup instead of DUMP.
  2. evision_flash.py enter starts the Evision bootloader.
  3. evision_flash.py flashes the stepping stone, evision_wch_stone.bin, in place of the stock firmware. The stone is
     a small program whose purpose is to call the WCH bootloader with P1.5 low.
  4. wch_isp.py flashes IMAGE through the WCH bootloader. IMAGE must be built with BOOTLOADER = wch-isp. On some
     keyboards, you may be asked to re-plug the USB cable; the script says when.

  python3 -I util/evision_wch_switch.py IMAGE (DUMP | --no-backup) [--expect VID:PID]

If a step fails, run the same command again. The script detects whether the keyboard is running stock firmware, in the
Evision bootloader, or in the WCH bootloader, and picks up from there as long as DUMP exists from an earlier run. It
never overwrites an existing DUMP; instead, it skips step 1 and uses the file without re-reading the flash. It still
rejects a DUMP that isn't 64 KB, lacks a boot marker at 0x27C0, or doesn't contain the Evision bootloader.

You can also switch a keyboard already running a QMK image that enters the Evision bootloader on Fn+Esc: press Fn+Esc,
then run the script with a 64 KB dump from evision_dump.py or an earlier run of this script. Passing --no-backup skips
step 1 and all dump checks, but without a dump you cannot restore the Evision bootloader or stock firmware.

Later flashes do not need this script. Fn+Esc, or Esc held while plugging in, starts the WCH bootloader, and
wch_isp.py flash writes the next image. To return to the Evision bootloader and the stock firmware, flash DUMP with
wch_isp.py.

Supports Linux and Windows using only the Python standard library. On Windows, the WCH bootloader requires the WinUSB
driver, or libusb-win32 where WinUSB cannot start it (see docs/wch_isp_bootloader.md).
"""
import argparse
import glob
import importlib.util
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
STONE = os.path.join(HERE, "evision_wch_stone.bin")
STOCK_ID = (0x320f, 0x5000)
EVISION_ID = (0x0c45, 0x7687)
WCH_ID = (0x4348, 0x55e0)
NAMES = {STOCK_ID: "stock firmware", EVISION_ID: "Evision bootloader", WCH_ID: "WCH bootloader"}
FLASH_SIZE = 0x10000
MARKER, MARKER_ADDR = bytes.fromhex("aa5533cc"), 0x27c0
EVISION_END = 0x2800
EVISION_DESCRIPTOR = bytes.fromhex("450c8776")   # 0c45:7687 in the Evision bootloader's device descriptor


def tool(name, *args):
    return [sys.executable, "-I", os.path.join(HERE, name)] + list(args)


def relpath(path):
    try:
        return os.path.relpath(path)
    except ValueError:                           # Windows raises ValueError when paths are on different drives
        return path


def show(cmd):
    """The command as one line, with the files of util/ relative to the working directory."""
    return " ".join([os.path.basename(cmd[0]), cmd[1]]
                    + [relpath(c) if c.startswith(HERE + os.sep) else c for c in cmd[2:]])


def run(cmd):
    print("\n$ %s" % show(cmd), flush=True)
    return subprocess.run(cmd).returncode == 0


def usb_devices():
    """{(vid, pid): [USB port]} of the USB devices that have one of the three IDs."""
    found = {}
    for d in glob.glob("/sys/bus/usb/devices/*"):
        try:
            vidpid = (int(open(d + "/idVendor").read(), 16), int(open(d + "/idProduct").read(), 16))
        except (OSError, ValueError):
            continue
        if vidpid in NAMES:
            found.setdefault(vidpid, []).append(os.path.basename(d))
    return found


# --- Windows: the same function on cfgmgr32 -------------------------------------------------------------------
if sys.platform == "win32":
    _spec = importlib.util.spec_from_file_location("usb_win", os.path.join(HERE, "usb_win.py"))
    _win = importlib.util.module_from_spec(_spec)
    _spec.loader.exec_module(_win)

    def usb_devices():
        """Return {(vid, pid): [location_path, ...]} for connected USB devices matching any of the three known
        IDs."""
        found = {}
        for vid, pid, location, _ in _win.usb_devices(set(NAMES)):
            found.setdefault((vid, pid), []).append(location)
        return found


def keyboard_state():
    """The one (vid, pid) of the keyboard, or None. Exit if more than one keyboard could be meant."""
    found = usb_devices()
    if len(found) > 1 or any(len(ports) > 1 for ports in found.values()):
        raise SystemExit("more than one keyboard found (%s); refusing. Unplug all but the one to switch."
                         % ", ".join("%04x:%04x at USB %s" % (vid, pid, p) for (vid, pid), ps in found.items()
                                     for p in ps))
    return next(iter(found), None)


def read_dump(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError as e:
        raise SystemExit("%s: %s" % (path, e.strerror or e))


def dump_problems(d):
    """Why the bytes d are not a dump of a keyboard with the Evision bootloader, as a list of strings."""
    if len(d) != FLASH_SIZE:
        return ["%d bytes, not a 64 KB dump" % len(d)]
    bad = []
    if d[MARKER_ADDR:MARKER_ADDR + 4] != MARKER:
        bad.append("no boot marker AA 55 33 CC at 0x27C0 (found %s)" % d[MARKER_ADDR:MARKER_ADDR + 4].hex(" "))
    if EVISION_DESCRIPTOR not in d[:EVISION_END]:
        bad.append("0x0000-0x27FF does not hold the Evision bootloader (no USB ID 0c45:7687 in it)")
    return bad


def accept_dump(path):
    """Exit unless the file at path is a dump the script accepts."""
    bad = dump_problems(read_dump(path))
    if bad:
        raise SystemExit("%s is not a dump the script accepts:\n  %s\nNothing has been changed on the keyboard."
                         % (path, "\n  ".join(bad)))


def usb_id(s):
    """argparse type for --expect: VID:PID in hex."""
    try:
        vid, pid = (int(x, 16) for x in s.split(":"))
        if 0 <= vid <= 0xffff and 0 <= pid <= 0xffff:
            return "%04x:%04x" % (vid, pid)
    except ValueError:
        pass
    raise argparse.ArgumentTypeError("%r is not VID:PID in hex (e.g. 5244:0580)" % s)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("image", help="QMK image built with BOOTLOADER = wch-isp")
    ap.add_argument("dump", nargs="?", help="file for the 64 KB dump of the keyboard's flash")
    ap.add_argument("--no-backup", action="store_true",
                    help="switch without a 64 KB dump (you won't be able to restore the Evision bootloader or stock "
                         "firmware if you don't already have a backup)")
    ap.add_argument("--expect", type=usb_id, help="VID:PID that QMK enumerates as, passed on to wch_isp.py")
    a = ap.parse_args()
    if a.no_backup and a.dump:
        ap.error("pass DUMP or --no-backup, not both")
    if not a.no_backup and not a.dump:
        ap.error("pass DUMP (path for the 64 KB dump), or --no-backup to switch without one")

    if os.path.exists(a.image) and os.path.getsize(a.image) == FLASH_SIZE:
        raise SystemExit("%s is a 64 KB dump, not a QMK image" % a.image)
    if a.dump and not os.path.isdir(os.path.dirname(os.path.abspath(a.dump))):
        raise SystemExit("%s: the directory does not exist" % a.dump)
    if not run(tool("wch_isp.py", "check", a.image)):
        raise SystemExit("%s: wch_isp.py does not accept the image" % a.image)

    state = keyboard_state()
    if state is None:
        raise SystemExit("\nno keyboard found in stock firmware (320f:5000), the Evision bootloader (0c45:7687), or "
                         "the WCH bootloader (4348:55e0). If your keyboard is running a QMK image that enters the "
                         "Evision bootloader on Fn+Esc, press Fn+Esc and run this command again with a 64 KB dump "
                         "from evision_dump.py or an earlier run. If you don't have a dump, pass --no-backup instead "
                         "of DUMP (you won't be able to restore the Evision bootloader or stock firmware). If it is "
                         "already running QMK with the WCH bootloader, you don't need this script; use wch_isp.py "
                         "flash instead.")
    print("\nkeyboard: %s (%04x:%04x)" % (NAMES[state], *state))

    steps = []                                           # (command, what to do after it succeeded)
    if a.no_backup:
        print("dump    : none (--no-backup); you won't be able to restore the Evision bootloader or stock firmware "
              "after switching if you don't already have a backup")
        if state == STOCK_ID:
            steps.append((tool("evision_flash.py", "enter"), None))
    elif state == STOCK_ID:
        if os.path.exists(a.dump):
            bad = dump_problems(read_dump(a.dump))
            if bad:
                raise SystemExit("%s exists and is not a dump the script accepts:\n  %s\nThe script does not "
                                 "overwrite it: name a new file." % (a.dump, "\n  ".join(bad)))
            print("dump    : %s holds the Evision bootloader and the boot marker" % a.dump)
        else:
            steps.append((tool("evision_dump.py", "--out", a.dump), lambda: accept_dump(a.dump)))
        steps.append((tool("evision_flash.py", "enter"), None))
    else:
        bad = dump_problems(read_dump(a.dump)) if os.path.exists(a.dump) else ["the file does not exist"]
        if bad:
            raise SystemExit("the keyboard is no longer in stock firmware, and %s is not a valid dump:\n  %s\nWithout "
                             "a dump, you cannot restore the Evision bootloader. If the dump is in another file, pass "
                             "that path instead; to continue without one, pass --no-backup instead of DUMP."
                             % (a.dump, "\n  ".join(bad)))
        print("dump    : %s holds the Evision bootloader and the boot marker" % a.dump)
    if state != WCH_ID:
        steps.append((tool("evision_flash.py", "flash", STONE, "--expect", "4348:55e0"), None))
    steps.append((tool("wch_isp.py", "flash", a.image, "--poll")
                  + (["--expect", a.expect] if a.expect else []), None))

    print("steps   :")
    for cmd, _ in steps:
        print("  " + show(cmd))
    for cmd, after in steps:
        if not run(cmd):
            raise SystemExit("\nstopped at this step. Run the same evision_wch_switch.py command again to "
                             "continue from the keyboard's current state.")
        if after:
            after()
    if a.no_backup:
        print("\nswitched: the keyboard is now running QMK with the WCH bootloader. Since it was switched without a "
              "dump, you cannot restore the Evision bootloader or stock firmware if you don't already have a backup.")
    else:
        print("\nswitched: the keyboard runs QMK with the WCH bootloader. Keep %s: flashing it with wch_isp.py "
              "returns the keyboard to the Evision bootloader and the stock firmware." % a.dump)


if __name__ == "__main__":
    main()
