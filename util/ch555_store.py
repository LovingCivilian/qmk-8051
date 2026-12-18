#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Back up QMK EEPROM from a CH555 keyboard and merge it into a firmware image.

wch_isp.py erases 0x0000-0xEFFF when flashing images. For keymaps that store QMK's EEPROM in code flash
(EEPROM_DRIVER = vendor), stored settings are lost. If your keymap defines REDRAGON_STORE_COMMANDS (like the K580 macro
keymap), you can back up the EEPROM over raw HID before flashing a new image. Then, before flashing a new image, merge
the backup into the image. The resulting image can be flashed as usual:

  python3 -I util/ch555_store.py backup BACKUP              # Back up EEPROM from your keyboard to BACKUP
  python3 -I util/ch555_store.py merge IMAGE BACKUP OUT     # Merge BACKUP into IMAGE, producing new image OUT
  python3 -I util/wch_isp.py flash OUT                      # Flash the merged OUT image

The backup command reads the EEPROM twice and only writes BACKUP if both reads match. The file starts with a 16-byte
header (magic "RDEE", format 1, a zero byte, then little-endian 16-bit VID, PID, EEPROM size, store address, and layout)
and is followed by the raw EEPROM data.

The merge command aborts if the target image does not contain a USB device descriptor matching the backup's VID:PID, or
if the application region extends into the store area expected by the backup. At keyboard startup, the firmware only
loads the backup store data if its EEPROM size and layout (CH555_EEPROM_LAYOUT) match the firmware's; otherwise it falls
back to QMK's defaults.

Runs on Linux and Windows using only the Python standard library.
"""
import argparse
import glob
import hashlib
import importlib.util
import os
import select
import struct
import sys
import time

QMK_IDS = {
    (0x5244, 0x0551): "K551",
    (0x5244, 0x0552): "K552",
    (0x5244, 0x0556): "K556",
    (0x5244, 0x0580): "K580",
    (0x5244, 0x0582): "K582",
    (0x5244, 0x0589): "K589",
}
RAW_PAGE = 0xff60                                # QMK raw HID usage page (interface 1)
RAW_LEN = 32                                     # raw HID report, no report ID
STORE_INFO, STORE_READ = 0x80, 0x81              # keyboards/redragon/common-ch555/redragon_ch555.c
STORE_CHUNK = RAW_LEN - 4                        # EEPROM bytes per STORE_READ reply
PAGE = 64
STORE_END = 0xf000                               # store end in WCH images (start of data flash)
BACKUP_MAGIC, BACKUP_FORMAT = b"RDEE", 1
BACKUP_HEADER = struct.Struct("<4sBBHHHHH")      # magic, format, 0, VID, PID, EEPROM size, store address, layout


# --- devices (Linux: sysfs and hidraw) ------------------------------------------------------------------------
def find_nodes(vid, pid):
    """[(node, iface1, devpath)] of the hidraw nodes of vid:pid."""
    hits = []
    for ue in glob.glob("/sys/class/hidraw/hidraw*/device/uevent"):
        try:
            with open(ue) as f:
                txt = f.read().upper()
        except OSError:                          # node removed since the glob
            continue
        if ("HID_ID=0003:0000%04X:0000%04X" % (vid, pid)) not in txt:
            continue
        devpath = os.path.realpath(os.path.dirname(ue))
        hits.append(("/dev/" + ue.split("/")[4], ":1.1/" in devpath, devpath))
    return sorted(hits)


def usb_dir(devpath):
    # devpath = .../1-2.2/1-2.2:1.1/0003:VVVV:PPPP.NNNN: the USB device dir is two levels up
    return os.path.dirname(os.path.dirname(devpath))


def usb_attrs(d):
    out = {}
    for k in ("idVendor", "idProduct", "bcdDevice", "manufacturer", "product", "serial"):
        try:
            with open(os.path.join(d, k)) as f:
                out[k] = f.read().strip()
        except OSError:
            out[k] = None
    return out


def usb_port(d):
    serial = usb_attrs(d)["serial"]
    return "USB %s%s" % (os.path.basename(d), ", serial %s" % serial if serial else "")


def report_page(devpath):
    """Usage page at the start of a HID interface's report descriptor, or None."""
    try:
        with open(os.path.join(devpath, "report_descriptor"), "rb") as f:
            d = f.read(3)
    except OSError:
        return None
    if d[:1] == b"\x06" and len(d) == 3:
        return d[1] | d[2] << 8
    if d[:1] == b"\x05" and len(d) >= 2:
        return d[1]
    return None


def open_node(node):
    return os.open(node, os.O_RDWR)


def close_node(fd):
    os.close(fd)


def write_report(fd, data):
    os.write(fd, data)


def read_report(fd, timeout):
    """One input report, or None if none arrives within timeout s."""
    rl, _, _ = select.select([fd], [], [], timeout)
    return os.read(fd, RAW_LEN + 1) if rl else None


if sys.platform == "win32":
    _spec = importlib.util.spec_from_file_location(
        "hid_win", os.path.join(os.path.dirname(os.path.abspath(__file__)), "hid_win.py"))
    _win = importlib.util.module_from_spec(_spec)
    _spec.loader.exec_module(_win)
    for _name in ("find_nodes", "usb_dir", "usb_attrs", "usb_port", "open_node", "close_node", "write_report",
                  "read_report"):
        globals()[_name] = getattr(_win, _name)
    # find_nodes marks interface 1 of a QMK ID only for its 0xFF60 collection
    report_page = lambda devpath: RAW_PAGE


# --- the store commands ---------------------------------------------------------------------------------------
def raw_node():
    """(node, USB device dir, (vid, pid)) of the keyboard's raw HID interface. Exit if there is none or several."""
    hits = [(node, usb_dir(devpath), ids) for ids in QMK_IDS for node, i1, devpath in find_nodes(*ids)
            if i1 and report_page(devpath) == RAW_PAGE]
    if len(hits) > 1:
        raise SystemExit("%d keyboards with raw HID found (%s); refusing. Unplug all but the one to use."
                         % (len(hits), "; ".join("%s at %s" % (n, usb_port(d)) for n, d, _ in hits)))
    if not hits:
        raise SystemExit("no keyboard with QMK's raw HID interface found (%s)"
                         % " or ".join("%04x:%04x" % i for i in QMK_IDS))
    return hits[0]


def store_command(fd, req):
    """Send a 32-byte store command; return the 32-byte reply whose bytes 0-3 match (byte 0 0xFF: refused).
    Other input reports are skipped."""
    write_report(fd, b"\x00" + req)              # report ID 0: not sent, the device has no report IDs
    deadline = time.monotonic() + 1.0
    while time.monotonic() < deadline:
        r = read_report(fd, max(0, deadline - time.monotonic()))
        if r is None:
            break
        if len(r) == RAW_LEN + 1:                # Windows: report ID 0 first
            r = r[1:]
        if len(r) == RAW_LEN and r[0] == 0xff:
            return r
        if len(r) == RAW_LEN and r[0] == req[0] and (req[0] != STORE_READ or r[1:4] == req[1:4]):
            return r
    raise SystemExit("no reply to store command 0x%02x within 1 s (only keymaps with REDRAGON_STORE_COMMANDS "
                     "answer the store commands)" % req[0])


def read_store(fd, size):
    data = bytearray()
    for off in range(0, size, STORE_CHUNK):
        n = min(STORE_CHUNK, size - off)
        r = store_command(fd, bytes([STORE_READ, off & 0xff, off >> 8, n]) + bytes(RAW_LEN - 4))
        if r[0] != STORE_READ:
            raise SystemExit("the keyboard refused to read %d bytes at offset %d" % (n, off))
        data += r[4:4 + n]
    return bytes(data)


def store_problem(size, addr):
    """Why a store of size EEPROM bytes at addr is not the store of an image for the WCH bootloader, or None."""
    if not size or size % PAGE or addr % PAGE:
        return "EEPROM size %d and store address 0x%04x are not whole 64-byte pages" % (size, addr)
    if addr + 2 * (size + PAGE) != STORE_END:
        return ("the store 0x%04x-0x%04x does not end at 0x%04x, as it does in images for the WCH bootloader"
                % (addr, addr + 2 * (size + PAGE) - 1, STORE_END - 1))
    return None


def do_backup(a):
    node, dev, (vid, pid) = raw_node()
    print("device : %04x:%04x  node %s (raw HID, %s)" % (vid, pid, node, usb_port(dev)))
    print("plan   : store info (0x%02x), then the EEPROM in %d-byte reads (0x%02x), twice; nothing is written to "
          "the keyboard" % (STORE_INFO, STORE_CHUNK, STORE_READ))
    fd = open_node(node)
    try:
        r = store_command(fd, bytes([STORE_INFO]) + bytes(RAW_LEN - 1))
        if r[0] != STORE_INFO:
            raise SystemExit("the firmware does not answer the store commands (only keymaps with "
                             "REDRAGON_STORE_COMMANDS do)")
        size, addr, layout = struct.unpack_from("<HHH", r, 2)
        problem = "format %d" % r[1] if r[1] != 1 else store_problem(size, addr)
        if problem:
            raise SystemExit("unexpected store info %s: %s" % (r[:8].hex(" "), problem))
        print("store  : EEPROM %d bytes, store 0x%04x-0x%04x, layout 0x%04x" % (size, addr, STORE_END - 1, layout))
        first = read_store(fd, size)
        second = read_store(fd, size)
    finally:
        close_node(fd)
    if first != second:
        raise SystemExit("the two reads differ (the EEPROM changed during the backup); nothing written. Retry.")
    with open(a.backup, "wb") as f:
        f.write(BACKUP_HEADER.pack(BACKUP_MAGIC, BACKUP_FORMAT, 0, vid, pid, size, addr, layout) + first)
    print("wrote  : %s (%d bytes; EEPROM sha256 %s)" % (a.backup, BACKUP_HEADER.size + size,
                                                        hashlib.sha256(first).hexdigest()))


# --- merge ----------------------------------------------------------------------------------------------------
def read_file(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError as e:
        raise SystemExit("%s: %s" % (path, e.strerror or e))


def usb_id_in(img):
    """(vid, pid) of the first USB device descriptor in img, or None."""
    i = img.find(b"\x12\x01")
    while i >= 0 and i + 18 <= len(img):
        if img[i + 3] in (1, 2) and img[i + 7] in (8, 16, 32, 64):     # bcdUSB 1.x or 2.x, bMaxPacketSize0
            return struct.unpack_from("<HH", img, i + 8)
        i = img.find(b"\x12\x01", i + 1)
    return None


def store_sum(data):
    """Sum of a slot's data as eeprom_ch555_code_flash.c computes it: rotate left by 1, then add, 16 bits."""
    s = 0
    for b in data:
        s = ((s << 1 | s >> 15) + b) & 0xffff
    return s


def slot_header(data, layout):
    """Header page of a slot with data (eeprom_ch555_code_flash.c): sequence number 1."""
    h = bytearray(PAGE)
    h[0:6] = b"QE" + (1).to_bytes(2, "little") + store_sum(data).to_bytes(2, "little")
    h[7:10] = layout.to_bytes(2, "little") + bytes([len(data) // PAGE])
    h[6] = (0xff - sum(h[:PAGE - 1])) & 0xff     # byte 6 is still 0 here, so the sum leaves it out
    h[PAGE - 1] = 0xa5
    return bytes(h)


def do_merge(a):
    img = read_file(a.image)
    raw = read_file(a.backup)
    if len(raw) < BACKUP_HEADER.size:
        raise SystemExit("%s is not a backup (too short)" % a.backup)
    magic, fmt, _, vid, pid, size, addr, layout = BACKUP_HEADER.unpack_from(raw)
    data = raw[BACKUP_HEADER.size:]
    if magic != BACKUP_MAGIC or fmt != BACKUP_FORMAT:
        raise SystemExit("%s is not a backup of format %d" % (a.backup, BACKUP_FORMAT))
    problem = store_problem(size, addr) or (len(data) != size and "%d data bytes, not %d" % (len(data), size))
    if problem:
        raise SystemExit("%s: %s" % (a.backup, problem))
    found = usb_id_in(img)
    if found != (vid, pid):
        raise SystemExit("%s is a backup of %04x:%04x, but %s holds %s" % (
            a.backup, vid, pid, a.image,
            "the USB device descriptor of %04x:%04x" % found if found else "no USB device descriptor"))
    if len(img) > addr:
        raise SystemExit("%s: %d bytes, which reach into the store at 0x%04x" % (a.image, len(img), addr))
    out = img + bytes(addr - len(img)) + data + slot_header(data, layout)
    with open(a.out, "wb") as f:
        f.write(out)
    print("backup : %s: %04x:%04x, EEPROM %d bytes (sha256 %s), layout 0x%04x" % (
        a.backup, vid, pid, size, hashlib.sha256(data).hexdigest()[:16], layout))
    print("wrote  : %s: %s (0x0000-0x%04x), the backup in the store's first slot (0x%04x-0x%04x)" % (
        a.out, a.image, len(img) - 1, addr, len(out) - 1))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("backup"); p.add_argument("backup"); p.set_defaults(fn=do_backup)
    p = sub.add_parser("merge"); p.add_argument("image"); p.add_argument("backup"); p.add_argument("out")
    p.set_defaults(fn=do_merge)
    a = ap.parse_args()
    a.fn(a)


if __name__ == "__main__":
    main()
