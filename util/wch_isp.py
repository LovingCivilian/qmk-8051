#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Flash a CH555 through the bootloader that WCH puts in the chip.

The WCH bootloader is at 0xF400, above the application and the data flash, and appears on USB as 4348:55e0. This
script writes 0x0000-0xEFFF through it, everything below the data flash. Nothing in the range is protected: a
keyboard's own bootloader at 0x0000 is overwritten together with the firmware. Keep a full dump of the flash from
before the first flash through the WCH bootloader. Flashing that dump is the only way to restore the original
bootloader.

Three things start the WCH bootloader. The firmware can call it, as QMK does for Fn+Esc and for Esc held while the
keyboard is plugged in. Or, the chip is powered up with P1.5 held low. Or, the chip starts the bootloader at every
power-up while the first two bytes of its flash read 00 00, as they do after an erase of the first page. In the last
case, a flash that stopped halfway can be repeated: plug the keyboard in again and run the same flash command.

  python3 -I util/wch_isp.py status                          # the 4348:55e0 devices that are connected
  python3 -I util/wch_isp.py check IMAGE                     # the image checks alone, no device needed
  python3 -I util/wch_isp.py flash IMAGE [--poll | --wait]   # erase, write, verify, then start the firmware
  python3 -I util/wch_isp.py verify FILE                     # compare FILE with the flash; writes nothing
  python3 -I util/wch_isp.py config                          # the chip's UID and bootloader version

IMAGE is either a firmware image linked at 0x0000 (at most 0xF000 bytes) or a full 64 KB chip dump, in which case only
0x0000-0xEFFF is written. Pass --poll to wait up to 15 s for the bootloader, or --wait to wait indefinitely (Ctrl-C to
cancel), so you can start the command before putting the keyboard into the bootloader. qmk flash passes --wait.

A flash erases 0x0000-0xEFFF, writes and verifies the image from its second page on, then writes and verifies the
first page, and resets the chip. The first page comes last so that the bootloader keeps starting at power-up until the
whole image is in place. After the reset, the script waits on the same USB port for the device to appear and prints its
ID. By default, it accepts any VID:PID found in the image's USB device descriptors (within 0x0000-0xEFFF), or any device
other than the bootloader if none are found there. Pass --expect VID:PID to wait for a specific ID instead.

On some chips, the bootloader cannot read flash after a call from the firmware, so it cannot verify. The reply to
IDENTIFY signals this limitation. In these cases, the script writes the image without its first page, together with a
small checker (wch_isp_checker.bin) in unused flash at 0xEE80-0xEFFF and a temporary first page that leads to it, and
resets the chip. The checker computes the CRC-32 of 0x0040-0xEFFF. Only if the CRC is correct, it writes the first page
of the image, erases itself and starts the firmware, so the flash holds the same bytes as after a normal flash.
Otherwise the bootloader comes back. If the image leaves no room for the checker, the checker does not start, or
--replug is given, the script erases the flash, asks you to unplug the keyboard and plug it in again, and then writes
and verifies in the session that follows the power-up.

The script refuses an image if: 1) it does not start with a jump, 2) it has an interrupt vector that is neither an
LJMP into the image nor RETI, or 3) it has no clr P1.5, lcall 0xF400 sequence. --force flashes such an image anyway.
The bootloader does not identify the keyboard model, so make sure the image you intend to flash is for the correct
board.

The script refuses to run if multiple 4348:55e0 devices are connected.

Supports Linux and Windows using only the Python standard library. On Linux, it talks to the bootloader over
usbfs (install util/udev/70-wch-isp.rules). On Windows, you need a one-time Zadig setup to install the
libusb-win32 driver (which provides libusb0.dll) for 4348:55e0; see docs/wch_isp_bootloader.md.
"""
import argparse
import ctypes
import errno
import glob
import hashlib
import importlib.util
import os
import struct
import sys
import time
import zlib
if sys.platform != "win32":
    import fcntl

ISP_ID = (0x4348, 0x55e0)
EP_OUT = 0x02
BULK = struct.Struct("@IIIP")  # struct usbdevfs_bulktransfer
USBDEVFS_BULK = (3 << 30) | (BULK.size << 16) | (ord("U") << 8) | 2
USBDEVFS_CLAIMINTERFACE = (2 << 30) | (4 << 16) | (ord("U") << 8) | 15
USBDEVFS_RELEASEINTERFACE = (2 << 30) | (4 << 16) | (ord("U") << 8) | 16
MCU_ISP = b"MCU ISP & WCH.CN"

CHIP_ID = 0x55
CODE_SIZE = 0xf000                       # 0x0000-0xEFFF; the data flash starts at 0xF000, the bootloader at 0xF400
FLASH_SIZE = 0x10000
PAGE = 64
CHUNK = 56                               # data bytes per packet: 64 - 3 (header) - 4 (address) - 1
ERASE_KB = CODE_SIZE // 1024             # 60
VECTORS = range(0x0003, 0x005c, 8)       # the CH555's interrupt vectors
LJMP, AJMP_MASK, AJMP, SJMP, RETI = 0x02, 0x1f, 0x01, 0x80, 0x32
ISP_CALL = bytes.fromhex("c29512f400")   # clr P1.5; lcall 0xF400: the bootloader stays in USB mode only with P1.5 low
CHECKER = "wch_isp_checker.bin"          # first-boot checker; source: wch_isp_checker/checker.asm
CHECKER_ADDR = 0xee80                    # page-aligned; the flash from here to 0xEFFF must be unused by the image
CHECKER_PAGE0 = 0xefbc                   # copy of the first page, then the CRC-32 of 0x0040-0xEFFB
CHECKER_JUMP = 0x0002                    # in the temporary first page, after the 00 00 that starts the bootloader
CHECKER_ERROR, CHECKER_DONE = 0xce, 0xcd # the result of the checker, in byte 6 of the first READ_CONFIG reply after it
CHECKER_TRIES = 6                        # resets, if the bootloader comes back without an error of the checker
BOOT_LOAD = 0x20                         # bBOOT_LOAD in config byte 4 of the READ_CONFIG reply

CMD_TIMEOUT_MS = 2000
ERASE_TIMEOUT_MS = 30000
POLL_TIMEOUT = 15                        # seconds to wait for the bootloader with --poll
REPLUG_TIMEOUT = 120                     # seconds to wait for the replug after the erase
LEAVE_TIMEOUT = 5                        # seconds for the bootloader to leave the bus after a reset
KEY_PAUSE = 3                            # seconds to release Esc before the next reset
APP_TIMEOUT = 30                         # seconds to wait for the firmware after the reset


class IspError(Exception):
    pass


# --- images ---------------------------------------------------------------------------------------------------
def read_file(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError as e:
        raise SystemExit("%s: %s" % (path, e.strerror or e))


def is_jump(op):
    return op == LJMP or op == SJMP or op & AJMP_MASK == AJMP


def check_image(img):
    """The problems of a firmware image linked at 0x0000, as a list of strings."""
    if not PAGE <= len(img) <= CODE_SIZE:
        return ["%d bytes: an image holds 64 to %d bytes (0x0000-0x%04X)" % (len(img), CODE_SIZE, CODE_SIZE - 1)]
    bad = []
    if not is_jump(img[0]):
        bad.append("0x0000 holds %s, not a jump" % img[:3].hex(" "))
    for v in VECTORS:
        if img[v] == RETI:
            continue
        if img[v] != LJMP or struct.unpack_from(">H", img, v + 1)[0] >= len(img):
            bad.append("vector 0x%04X holds %s, neither an LJMP into the image nor RETI (an image for a "
                       "bootloader at 0x0000?)" % (v, img[v:v + 3].hex(" ")))
            break
    if ISP_CALL not in img:
        bad.append("no call of the bootloader (%s: clr P1.5; lcall 0xF400): once this image runs, only P1.5 held "
                   "low at power-up starts the bootloader" % ISP_CALL.hex(" "))
    return bad


def load(path, force=False):
    """The bytes to write (whole pages) and a description of the file. Exit when the file fails the checks."""
    img = read_file(path)
    if len(img) == FLASH_SIZE:
        kind = "a 64 KB dump"
        bad = [] if is_jump(img[0]) else ["0x0000 holds %s, not a jump%s" % (
            img[:3].hex(" "), ": with 00 00 there the chip starts the bootloader at every power-up"
            if img[:2] == b"\x00\x00" else "")]
    else:
        kind = "a firmware image"
        bad = check_image(img)
    if bad and not force:
        raise SystemExit("%s: not accepted:\n  %s\n--force flashes it anyway." % (path, "\n  ".join(bad)))
    if bad:
        print("WARNING, flashing with --force:\n  %s" % "\n  ".join(bad))
    data = img[:CODE_SIZE]
    data += bytes(-len(data) % PAGE)                     # erased flash reads 00
    print("file    : %s, %d bytes, sha256 %s" % (path, len(img), hashlib.sha256(img).hexdigest()))
    print("          %s; writes 0x0000-0x%04X" % (kind, len(data) - 1))
    return data


def seal(data):
    """The 60 KB to write with the checker, or a string that says why the checker cannot be added to data.

    The temporary first page is 00 00 (NOP) and an LJMP to the checker: a software reset starts the checker, a power-up
    the bootloader. The checker replaces it by the first page of data and erases itself."""
    try:
        code = read_file(os.path.join(os.path.dirname(os.path.abspath(__file__)), CHECKER))
    except SystemExit as e:
        return str(e)
    if len(code) > CHECKER_PAGE0 - CHECKER_ADDR:
        return "%s is too long" % CHECKER
    full = bytearray(data + bytes(CODE_SIZE - len(data)))
    if full[:2] == b"\x00\x00":
        return "the image starts with 00 00"
    if any(full[CHECKER_ADDR:]):
        return "the image uses 0x%04X-0x%04X" % (CHECKER_ADDR, CODE_SIZE - 1)
    full[CHECKER_ADDR:CHECKER_ADDR + len(code)] = code
    full[CHECKER_PAGE0:CHECKER_PAGE0 + PAGE] = full[:PAGE]
    full[CODE_SIZE - 4:] = struct.pack("<I", zlib.crc32(full[PAGE:CODE_SIZE - 4]))
    full[:PAGE] = bytes(PAGE)
    full[CHECKER_JUMP:CHECKER_JUMP + 3] = bytes([LJMP]) + struct.pack(">H", CHECKER_ADDR)
    return bytes(full)


def usb_ids_in(img):
    """[(vid, pid)] of the USB device descriptors in img, in address order, each ID once."""
    ids = {}
    i = img.find(b"\x12\x01")
    while i >= 0 and i + 18 <= len(img):
        bcd_usb, max_packet0 = img[i + 2] | img[i + 3] << 8, img[i + 7]
        if bcd_usb in (0x0100, 0x0110, 0x0200, 0x0201, 0x0210) and max_packet0 in (8, 16, 32, 64):
            ids[struct.unpack_from("<HH", img, i + 8)] = None
        i = img.find(b"\x12\x01", i + 1)
    return list(ids)


def id_list(ids, sep):
    return sep.join("%04x:%04x" % i for i in ids)


# --- devices --------------------------------------------------------------------------------------------------
def usb_devices(ids=None):
    """[(vid, pid, port, sysfs dir)] of the USB devices with an ID in ids, or of all of them."""
    hits = []
    for d in glob.glob("/sys/bus/usb/devices/*"):
        try:
            vidpid = (int(open(d + "/idVendor").read(), 16), int(open(d + "/idProduct").read(), 16))
        except (OSError, ValueError):
            continue
        if ids is None or vidpid in ids:
            hits.append((vidpid[0], vidpid[1], os.path.basename(d), d))
    return sorted(hits, key=lambda h: h[2])


def the_isp():
    """Return (vid, pid, port, device) for the connected 4348:55e0 device, or None if not found. Exits if more than
    one is connected."""
    hits = usb_devices({ISP_ID})
    if len(hits) > 1:
        raise SystemExit("%d WCH bootloaders found (USB %s); refusing. Unplug all but the one to use."
                         % (len(hits), ", ".join(h[2] for h in hits)))
    return hits[0] if hits else None


def wait_at_port(port, ids, timeout):
    """Wait up to timeout seconds for a device at port with a VID:PID in ids (or any ID other than the bootloader's
    if ids is None). Returns (vid, pid, port, device), or None on timeout."""
    deadline = time.monotonic() + timeout
    while True:
        hits = [h for h in usb_devices(ids) if h[2] == port and (ids or (h[0], h[1]) != ISP_ID)]
        if hits:
            return hits[0]
        if time.monotonic() >= deadline:
            return None
        time.sleep(0.25)


def bulk(fd, ep, data=None, length=64, timeout=CMD_TIMEOUT_MS):
    buf = ctypes.create_string_buffer(data, len(data)) if data is not None else ctypes.create_string_buffer(length)
    n = len(data) if data is not None else length
    # mutable: with an immutable buffer, ioctl() returns the copied buffer instead of the byte count
    r = fcntl.ioctl(fd, USBDEVFS_BULK, bytearray(BULK.pack(ep, n, timeout, ctypes.addressof(buf))))
    return buf.raw[:r]


def usb_bcd(d):
    """Return bcdDevice for the device at sysfs directory d as 4 hex digits, or "?" if unreadable."""
    try:
        return open(d + "/bcdDevice").read().strip()
    except OSError:
        return "?"


def open_device(d):
    """Open the device at sysfs directory d via usbfs, claim interface 0, and return (fd, bulk_in_ep, device_node)."""
    deadline = time.monotonic() + 5                      # the interface appears after the device
    while True:
        ep_in = [int(os.path.basename(e)[3:], 16) for e in glob.glob(d + "/%s:1.0/ep_*" % os.path.basename(d))]
        ep_in = [e for e in ep_in if e & 0x80]
        if len(ep_in) == 1:
            break
        if time.monotonic() >= deadline:
            raise IspError("expected one IN endpoint on interface 0 of the bootloader, found %s" % ep_in)
        time.sleep(0.1)
    node = "/dev/bus/usb/%03d/%03d" % (int(open(d + "/busnum").read()), int(open(d + "/devnum").read()))
    deadline = time.monotonic() + 10                     # udev sets the permissions of a new node
    while not os.access(node, os.R_OK | os.W_OK):
        if time.monotonic() >= deadline:
            raise IspError("no read/write access to %s (is util/udev/70-wch-isp.rules installed?)" % node)
        time.sleep(0.1)
    fd = os.open(node, os.O_RDWR)
    try:
        fcntl.ioctl(fd, USBDEVFS_CLAIMINTERFACE, bytearray(struct.pack("I", 0)))
    except OSError:
        os.close(fd)
        raise
    return fd, ep_in[0], node


def close_device(fd):
    try:
        fcntl.ioctl(fd, USBDEVFS_RELEASEINTERFACE, bytearray(struct.pack("I", 0)))
    except OSError:                                      # the device has left the bus
        pass
    os.close(fd)


# --- Windows equivalents using cfgmgr32 and libusb0.dll -------------------------------------------------------
if sys.platform == "win32":
    _spec = importlib.util.spec_from_file_location(
        "usb_win", os.path.join(os.path.dirname(os.path.abspath(__file__)), "usb_win.py"))
    _win = importlib.util.module_from_spec(_spec)
    _spec.loader.exec_module(_win)
    for _name in ("usb_devices", "usb_bcd", "open_device", "close_device", "bulk"):
        globals()[_name] = getattr(_win, _name)


class Isp:
    """Communicates with interface 0 of the 4348:55e0 bootloader (via usbfs on Linux, libusb0.dll on Windows).

    A request is the command byte, the payload length as 16 bits little-endian, and the payload. A reply is the
    command byte, one byte without meaning, the length as 16 bits, a status byte, and data. Requests go to bulk
    endpoint 2; the bulk IN endpoint is discovered from the device."""

    def __init__(self, hit):
        self.port = hit[2]
        self.fd, self.ep_in, node = open_device(hit[3])
        print("device  : WCH bootloader at USB %s (%s), bcdDevice %s, bulk OUT 0x%02x, IN 0x%02x" % (
            self.port, node, usb_bcd(hit[3]), EP_OUT, self.ep_in), flush=True)
        self.key = None

    def close(self):
        if self.fd is None:
            return
        close_device(self.fd)
        self.fd = None

    def xfer(self, cmd, payload, timeout=CMD_TIMEOUT_MS, show=False):
        req = bytes([cmd]) + struct.pack("<H", len(payload)) + payload
        if show:
            print("=> %s  %s" % (req[:3].hex(" "), req[3:].hex(" ")))
        try:
            bulk(self.fd, EP_OUT, req, timeout=timeout)
            rep = bulk(self.fd, self.ep_in, timeout=timeout)
        except OSError as e:
            if e.errno == errno.ETIMEDOUT:
                raise IspError("no reply to %02X within %d ms" % (cmd, timeout))
            raise
        if show:
            print("<= %s  %s" % (rep[:4].hex(" "), rep[4:].hex(" ")))
        if len(rep) < 5 or rep[0] != cmd:
            raise IspError("reply %s to %02X" % (rep.hex(" "), cmd))
        return rep

    def read_config(self):
        """READ_CONFIG (A7) with mask 1f: (bBOOT_LOAD, BTVER, UID). bBOOT_LOAD is set after a power-up entry and
        clear after a call from the firmware. The command also sets bCODE_WE, which the writes need."""
        rep = self.xfer(0xA7, bytes([0x1f, 0]))
        self.config = rep
        if rep[4] != 0x1f or len(rep) < 30:
            raise IspError("READ_CONFIG reply %s" % rep.hex(" "))
        return bool(rep[10] & BOOT_LOAD), rep[18:22], rep[22:30]

    def identify(self):
        """IDENTIFY (A1). The bootloader compares the string with a copy in its own code by MOVC, so the command
        fails (f1) in a session in which the bootloader reads no flash, and VERIFY would fail as well."""
        rep = self.xfer(0xA1, bytes([CHIP_ID, 0x11]) + MCU_ISP)
        return rep[4] == CHIP_ID and rep[5] == 0x11

    def set_key(self, uid):
        """ISP_KEY (A3) with a seed of 30 equal bytes, the sum of the 8 UID bytes. The key that follows from it
        is 00 x 7, 55, and the reply is the sum of the key bytes."""
        rep = self.xfer(0xA3, bytes([sum(uid) & 0xff]) * 30)
        if rep[4] != CHIP_ID:
            raise IspError("ISP_KEY reply %02X, not the key sum %02X" % (rep[4], CHIP_ID))
        self.key = bytes(7) + bytes([CHIP_ID])

    def erase(self):
        """ERASE (A4) of ERASE_KB kilobytes in 64-byte pages from 0x0000 upward. The bootloader accepts 8 KB or
        more and has no upper bound; 60 KB ends at 0xEFFF. ERASE is the only command that clears the write lock
        the bootloader sets at its start, so every session that writes begins with it."""
        rep = self.xfer(0xA4, bytes([ERASE_KB]), timeout=ERASE_TIMEOUT_MS)
        if rep[4] != 0:
            raise IspError("ERASE status %02X" % rep[4])

    def _packets(self, cmd, addr, data, what):
        """PROGRAM or VERIFY of data at addr in packets of CHUNK bytes, each the 32-bit address, one unused byte
        and the data XOR the key; return the first failing address or None."""
        for off in range(0, len(data), CHUNK):
            part = data[off:off + CHUNK]
            enc = bytes(x ^ self.key[i % 8] for i, x in enumerate(part))
            rep = self.xfer(cmd, struct.pack("<I", addr + off) + b"\x00" + enc)
            if rep[4] != 0:
                print("  %-8s 0x%04X: status %02X" % (what, addr + off, rep[4]), flush=True)
                return addr + off
        return None

    def program(self, addr, data):
        """PROGRAM (A5). The bootloader collects the data of a 64-byte page and writes the page when it is
        complete, so the packets must run from a page boundary without gaps."""
        assert addr % PAGE == 0 and len(data) % PAGE == 0
        return self._packets(0xA5, addr, data, "program")

    def verify(self, addr, data):
        """VERIFY (A6) compares by MOVC: f5 on a mismatch, then fe for every VERIFY until the next ERASE."""
        return self._packets(0xA6, addr, data, "verify")

    def end(self):
        """ISP_END (A2) with payload 01: the bootloader resets the chip at once, before the reply is read."""
        bulk(self.fd, EP_OUT, b"\xa2\x01\x00\x01")
        try:
            bulk(self.fd, self.ep_in, timeout=500)
        except OSError:
            pass


def open_isp(poll, wait=False):
    hit = the_isp()
    if not hit and (poll or wait):
        if wait:
            print("waiting for the WCH bootloader (4348:55e0); Ctrl-C to cancel ...", flush=True)
        else:
            print("waiting up to %d s for the WCH bootloader (4348:55e0) ..." % POLL_TIMEOUT, flush=True)
        deadline = None if wait else time.monotonic() + POLL_TIMEOUT
        while not hit and (deadline is None or time.monotonic() < deadline):
            time.sleep(0.25)
            hit = the_isp()
    if not hit:
        raise SystemExit("no WCH bootloader (4348:55e0) found. Start it from the firmware (QMK: Fn+Esc, or Esc "
                         "held while plugging in), or hold P1.5 low at power-up.")
    try:
        return Isp(hit)
    except (IspError, OSError) as e:
        raise SystemExit("%s; nothing was sent" % e)


# --- flash ----------------------------------------------------------------------------------------------------
def start_session(isp):
    """READ_CONFIG, IDENTIFY, ISP_KEY; return (bBOOT_LOAD, readable, UID)."""
    boot_load, btver, uid = isp.read_config()
    readable = isp.identify()
    isp.set_key(uid)
    print("  session  UID %s, BTVER %s, bBOOT_LOAD %d (%s), IDENTIFY %s" % (
        uid.hex(" "), btver.hex(" "), boot_load, "power-up entry" if boot_load else "called from the firmware",
        "ok: the bootloader reads the flash" if readable else "f1: the bootloader reads no flash in this session"),
        flush=True)
    return boot_load, readable, uid


def check_uid(isp, uid2, uid, advice=""):
    """Exit unless uid2, from the first reply of a new session, is uid."""
    if uid2 != uid:
        uid2 = isp.read_config()[2]                      # one first reply of a session has shown other bytes
    if uid2 != uid:
        raise SystemExit("the chip that came back has UID %s, not %s: another keyboard. Nothing was written to it.%s"
                         % (uid2.hex(" "), uid.hex(" "), advice))


def write_all(isp, data, state):
    """ERASE, then PROGRAM and VERIFY from the second page to the end, then the first page. Raise IspError on a
    failure."""
    isp.erase()
    print("  erase    0x0000-0x%04X" % (CODE_SIZE - 1), flush=True)
    for addr, part, what in ((PAGE, data[PAGE:], "0x%04X-0x%04X" % (PAGE, len(data) - 1)),
                             (0, data[:PAGE], "0x0000-0x%04X (last)" % (PAGE - 1))):
        if not part:
            continue
        state["page0"] = addr == 0
        a = isp.program(addr, part)
        if a is not None:
            raise IspError("PROGRAM failed in the page 0x%04X" % (a & ~(PAGE - 1)))
        print("  program  %s" % what, flush=True)
        a = isp.verify(addr, part)
        if a is not None:
            raise IspError("VERIFY failed at 0x%04X-0x%04X" % (a, min(a + CHUNK, addr + len(part)) - 1))
        print("  verify   %s identical" % what, flush=True)


def write_sealed(isp, full, used):
    """ERASE, then PROGRAM the image (used bytes) from its second page on, the checker, and the temporary first page.
    Return False if the bootloader reports an error. The first two bytes stay 00 00, so the bootloader starts at every
    power-up."""
    isp.erase()
    print("  erase    0x0000-0x%04X" % (CODE_SIZE - 1), flush=True)
    for addr, end, what in ((PAGE, min(used, CHECKER_ADDR), ""), (CHECKER_ADDR, CODE_SIZE, " (checker)"),
                            (0, PAGE, " (temporary: jump to the checker)")):
        if addr >= end:
            continue
        if isp.program(addr, full[addr:end]) is not None:
            return False
        print("  program  0x%04X-0x%04X%s" % (addr, end - 1, what), flush=True)
    return True


def checker_reason(rep):
    """Why the checker went back to the bootloader. It leaves the reason in the bytes of the first READ_CONFIG reply
    that the bootloader does not write in a session after a call from the firmware."""
    return {1: "wrong CRC-32 (register %s)" % rep[18:22][::-1].hex(), 2: "unknown version of the bootloader",
            3: "the first page did not read back as written"}.get(rep[7], "unknown reason %d" % rep[7])


def wait_for_checker(port, ids):
    """Wait for the bootloader at port to leave the bus, then for the device that appears there: the bootloader, or the
    firmware with an ID in ids (any ID if ids is empty). Return (vid, pid, port, device). After the timeout, return a
    device with another ID that is at port, or None."""
    deadline = time.monotonic() + LEAVE_TIMEOUT
    while True:
        here = [h for h in usb_devices({ISP_ID}) if h[2] == port]
        if not here:
            break
        if time.monotonic() >= deadline:
            return here[0]
        time.sleep(0.05)
    deadline = time.monotonic() + APP_TIMEOUT
    while True:
        here = [h for h in usb_devices() if h[2] == port]
        for h in here:
            if (h[0], h[1]) == ISP_ID or not ids or (h[0], h[1]) in ids:
                return h
        if time.monotonic() >= deadline:
            return here[0] if here else None
        time.sleep(0.1)


def run_checker(isp, uid, ids, state):
    """Reset the chip and follow the checker. Return (device, isp, readable). device is the firmware that started. If it
    is None, the image is not complete, and isp is the open bootloader: after an error of the checker, or readable after
    a replug.

    The bootloader can also come back without an error of the checker: QMK calls it at its start while Esc is held. The
    image is complete then, so this function never erases it. It asks for the key and resets the chip again.

    state["checker"] is "started" from the first reset on, and "done" when the checker reported the complete image."""
    try:
        for tries in range(CHECKER_TRIES):
            if tries:
                time.sleep(KEY_PAUSE)
            port = isp.port
            isp.end()
            state["checker"] = state["checker"] or "started"
            isp.close()
            print("reset sent; the checker computes the CRC and starts the firmware ...", flush=True)
            hit = wait_for_checker(port, ids)
            if hit and (hit[0], hit[1]) == ISP_ID:
                time.sleep(0.5)
                hit = wait_at_port(port, {ISP_ID}, LEAVE_TIMEOUT)    # it may have left the bus again
            replugged = not hit
            if replugged:
                print("  neither the firmware nor the bootloader appeared")
                hit = replug(port, "The checker did not start the firmware.", ids)
            if (hit[0], hit[1]) != ISP_ID:
                return hit, isp, False
            isp = Isp(hit)
            boot_load, readable, uid2 = start_session(isp)
            result = bytes(8) if replugged else isp.config       # a power-up erases the result of the checker
            check_uid(isp, uid2, uid)
            if readable:
                return None, isp, True
            if result[6] == CHECKER_ERROR:
                print("  the bootloader came back: the checker found an error")
                print("  checker  %s" % checker_reason(result), flush=True)
                return None, isp, False
            if result[6] == CHECKER_DONE:
                state["checker"] = "done"
                print("  checker  the image is complete, but the firmware called the bootloader", flush=True)
            else:
                print("  checker  it left no result", flush=True)
            if tries < CHECKER_TRIES - 1:
                print("Is Esc held? Release all keys of the keyboard. The next reset follows in %d s." % KEY_PAUSE,
                      flush=True)
        raise SystemExit("the bootloader came back after %d resets%s. Nothing was erased. Release all keys, unplug the "
                         "keyboard and plug it in again. If the firmware does not start, run the flash again with "
                         "--replug." % (CHECKER_TRIES,
                                        ", although the image is written and verified" if state["checker"] == "done"
                                        else ""))
    except BaseException:
        isp.close()
        raise


def replug(port, why="Erased.", ids=None):
    """Wait for the bootloader at port to disconnect and for a new one to appear, then return its (vid, pid, port,
    device). Ignores bootloaders that were already connected. With ids, the USB IDs of the firmware (or an empty list),
    the image may be complete, so the firmware is returned as well: any device at port, or one with an ID in ids at a
    port that had no device before."""
    erased = ids is None
    print("\n%s Unplug the keyboard, then plug it in again.%s" % (
        why, " The bootloader starts at power-up now." if erased else ""), flush=True)
    others = {h[2] for h in usb_devices({ISP_ID}) if h[2] != port}
    used = {h[2] for h in usb_devices() if h[2] != port}
    advice = ("The flash is erased, so the chip starts the bootloader at every power-up; run the flash again" if erased
              else "The image may be complete, so a power-up may start the firmware and not the bootloader. If the "
                   "firmware does not work, start the bootloader (QMK: hold Esc while plugging in; or hold P1.5 low at "
                   "power-up) and run the flash again")
    deadline = time.monotonic() + REPLUG_TIMEOUT
    while any(h[2] == port for h in usb_devices({ISP_ID})):
        if time.monotonic() >= deadline:
            raise SystemExit("the bootloader is still connected after %d s. %s." % (REPLUG_TIMEOUT, advice))
        time.sleep(0.25)
    while time.monotonic() < deadline:
        back = [h for h in usb_devices({ISP_ID}) if h[2] not in others]
        if len(back) == 1:
            time.sleep(0.5)                              # the interface appears after the device
            return back[0]
        if len(back) > 1:
            raise SystemExit("%d bootloaders came back (USB %s); refusing. %s with only this keyboard connected."
                             % (len(back), ", ".join(h[2] for h in back), advice))
        now = usb_devices()
        other = [h for h in now if h[2] == port]
        if not erased:
            other += [h for h in now if h[2] not in used and (h[0], h[1]) in ids]
            if other:
                return other[0]
        elif other:
            raise SystemExit("%04x:%04x came back at USB %s, not the bootloader: the erase did not reach the first "
                             "page although the bootloader reported success. Nothing else was written."
                             % (other[0][0], other[0][1], port))
        time.sleep(0.25)
    raise SystemExit("nothing came back within %d s. %s." % (REPLUG_TIMEOUT, advice if not erased else
                     "If the erase took effect, the chip starts the bootloader at every power-up; run the flash again"))


def do_flash(a):
    data = load(a.image, a.force)
    expect = [a.expect] if a.expect else usb_ids_in(data)
    names = id_list(expect, " or ") or "the firmware"
    if expect and not a.expect:
        print("          USB device descriptors in 0x0000-0x%04X: %s" % (len(data) - 1, id_list(expect, ", ")))
    print("plan    : A7 READ_CONFIG, A1 IDENTIFY, A3 ISP_KEY; if the bootloader reads no flash in this session:\n"
          "          A4 erase, A5 with a temporary first page, A2 reset; the checker verifies, writes the first page\n"
          "          and erases itself;\n"
          "          otherwise A4 erase, replug, A7, A1, A3\n"
          "          A4 erase 0x0000-0x%04X, A5/A6 0x%04X-0x%04X, A5/A6 0x0000-0x%04X, A2 reset, wait for %s"
          % (CODE_SIZE - 1, PAGE, len(data) - 1, PAGE - 1, names))
    print("          The bootloader does not say which keyboard it is in: make sure the image is for this board.")
    isp = open_isp(a.poll, a.wait)
    erased = False
    state = {"page0": False, "checker": None}
    try:
        try:
            boot_load, readable, uid = start_session(isp)
            if not readable:
                if boot_load:
                    raise SystemExit("IDENTIFY fails after a power-up entry, so a write could not be verified. "
                                     "Nothing was written.")
                sealed = "--replug" if a.replug else seal(data)
                erased = True                            # an error of the erase request may come after the erase
                if isinstance(sealed, str):
                    print("  no checker: %s" % sealed, flush=True)
                elif write_sealed(isp, sealed, len(data)):
                    hit, isp, readable = run_checker(isp, uid, expect, state)
                    state["checker"] = None              # the firmware runs, or the image is not complete
                    if hit:
                        print("%04x:%04x enumerated at USB %s" % (hit[0], hit[1], hit[2]))
                        print("The checker found the CRC correct, wrote the first page and erased itself.")
                        if expect and (hit[0], hit[1]) not in expect:
                            raise SystemExit("%s did not appear at USB %s, but %04x:%04x did. The image was written "
                                             "and verified; check the USB ID of the firmware."
                                             % (names, hit[2], hit[0], hit[1]))
                        return
            if not readable:
                isp.erase()
                print("  erase    0x0000-0x%04X (no VERIFY in this session)" % (CODE_SIZE - 1), flush=True)
                isp.close()
                isp = Isp(replug(isp.port))
                boot_load, readable, uid2 = start_session(isp)
                check_uid(isp, uid2, uid, " The erased keyboard starts the bootloader at every power-up; plug in only "
                                          "that one and run the flash again.")
                if not readable:
                    raise SystemExit("IDENTIFY fails after the power-up entry too, so a write could not be "
                                     "verified. Nothing was written. The flash is erased: the chip starts the "
                                     "bootloader at every power-up.")
            erased = True
            write_all(isp, data, state)
        except (OSError, IspError, KeyboardInterrupt) as e:
            msg = "interrupted" if isinstance(e, KeyboardInterrupt) else str(e)
            if state["page0"]:
                raise SystemExit("ABORT: %s, while the first page was being written. Do not unplug the keyboard: "
                                 "run the flash again now, in this session. After a replug the chip may start "
                                 "neither the firmware nor the bootloader; then only P1.5 held low at power-up "
                                 "starts the bootloader." % msg)
            if state["checker"]:
                raise SystemExit("ABORT: %s. %s Release all keys, unplug the keyboard and plug it in again. If the "
                                 "bootloader starts and not the firmware, run the flash again."
                                 % (msg, "The image is written and verified." if state["checker"] == "done" else
                                    "The checker works without this script, so the image may be complete."))
            if erased:
                raise SystemExit("ABORT: %s. The flash may be erased or partly written. Run the flash again; if "
                                 "the bootloader is gone, replug first (with the first page erased it starts at "
                                 "power-up)." % msg)
            raise SystemExit("ABORT before the erase: %s. Nothing was written." % msg)
        try:
            isp.end()
        except OSError as e:
            raise SystemExit("ISP_END failed: %s. The flash is written and verified; a replug starts it." % e)
    finally:
        isp.close()
    print("reset sent; waiting up to %d s for %s at USB %s ..." % (APP_TIMEOUT, names, isp.port), flush=True)
    time.sleep(0.5)                                      # the bootloader leaves the bus first
    h = wait_at_port(isp.port, expect or None, APP_TIMEOUT)
    if not h:
        raise SystemExit("%s did not appear at USB %s within %d s. The image was written and verified; run 'status' "
                         "or %s to check how the keyboard enumerated."
                         % (names, isp.port, APP_TIMEOUT, "open Device Manager" if sys.platform == "win32"
                            else "'lsusb'"))
    print("%04x:%04x enumerated at USB %s" % (h[0], h[1], h[2]))


def do_status(a):
    hits = usb_devices({ISP_ID})
    for vid, pid, port, d in hits:
        print("%04x:%04x WCH bootloader at USB %s, bcdDevice %s" % (vid, pid, port, usb_bcd(d)))
    if not hits:
        print("no WCH bootloader (4348:55e0) found")


def do_check(a):
    data = load(a.image, a.force)
    ids = usb_ids_in(data)
    if ids:
        print("          USB device descriptors in 0x0000-0x%04X: %s" % (len(data) - 1, id_list(ids, ", ")))
    print("ok")


def do_config(a):
    isp = open_isp(a.poll)
    try:
        boot_load, btver, uid = isp.read_config()
    finally:
        isp.close()
    print("UID %s, BTVER %s, bBOOT_LOAD %d (%s)" % (uid.hex(" "), btver.hex(" "), boot_load,
                                                   "power-up entry" if boot_load else "called from the firmware"))


def do_verify(a):
    data = read_file(a.file)
    if len(data) == FLASH_SIZE:
        data = data[:CODE_SIZE]
    elif len(data) > CODE_SIZE:
        raise SystemExit("%s: longer than the code flash (0x%04X bytes) and not a 64 KB dump" % (a.file, CODE_SIZE))
    data += bytes(-len(data) % 8)                        # VERIFY compares multiples of 8 bytes
    isp = open_isp(a.poll)
    try:
        boot_load, readable, uid = start_session(isp)
        if not readable:
            raise SystemExit("the bootloader reads no flash in this session, so VERIFY cannot work. Unplug the "
                             "keyboard and plug it in again with P1.5 held low, or compare after a flash.")
        bad = isp.verify(0, data)
    finally:
        isp.close()
    if bad is not None:
        raise SystemExit("MISMATCH in 0x%04X-0x%04X" % (bad, min(bad + CHUNK, len(data)) - 1))
    print("identical: 0x0000-0x%04X" % (len(data) - 1))


def usb_id(s):
    """argparse type for --expect: VID:PID in hex."""
    try:
        vid, pid = (int(x, 16) for x in s.split(":"))
        if 0 <= vid <= 0xffff and 0 <= pid <= 0xffff:
            return vid, pid
    except ValueError:
        pass
    raise argparse.ArgumentTypeError("%r is not VID:PID in hex (e.g. 5244:0580)" % s)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("status"); p.set_defaults(fn=do_status)
    p = sub.add_parser("check"); p.add_argument("image")
    p.add_argument("--force", action="store_true", help="accept an image that fails the checks")
    p.set_defaults(fn=do_check)
    p = sub.add_parser("flash"); p.add_argument("image")
    g = p.add_mutually_exclusive_group()
    g.add_argument("--poll", action="store_true", help="wait up to %d s for the bootloader" % POLL_TIMEOUT)
    g.add_argument("--wait", action="store_true", help="wait indefinitely for the bootloader")
    p.add_argument("--force", action="store_true", help="flash an image that fails the checks")
    p.add_argument("--replug", action="store_true", help="do not use the checker: on a chip that needs it, erase, ask "
                                                         "for a replug, then write and verify")
    p.add_argument("--expect", type=usb_id, help="VID:PID to wait for after reset (default: IDs from the image's USB "
                                                 "device descriptors; otherwise any non-bootloader device on the same "
                                                 "USB port)")
    p.set_defaults(fn=do_flash)
    p = sub.add_parser("verify"); p.add_argument("file")
    p.add_argument("--poll", action="store_true", help="wait up to %d s for the bootloader" % POLL_TIMEOUT)
    p.set_defaults(fn=do_verify)
    p = sub.add_parser("config")
    p.add_argument("--poll", action="store_true", help="wait up to %d s for the bootloader" % POLL_TIMEOUT)
    p.set_defaults(fn=do_config)
    a = ap.parse_args()
    try:
        a.fn(a)
    except KeyboardInterrupt:
        raise SystemExit("interrupted")


if __name__ == "__main__":
    main()
