# SPDX-License-Identifier: GPL-2.0-or-later
"""Windows USB access for wch_isp.py, evision_wch_switch.py, and hid_win.py, including devices without a HID
interface. For wch_isp.py, this module mirrors the Linux sysfs/usbfs functions with matching names and return
values. It enumerates devices via cfgmgr32 using ctypes from the standard library, and opens the WCH bootloader
through libusb0.dll (installed in System32 by the libusb-win32 driver package).

WinUSB is not used because it fails to start the WCH bootloader on a root port (problem code 10). During device
startup, KMDF sends GET_STATUS followed by SET_CONFIGURATION. The bootloader stalls GET_STATUS, and the CH555
keeps returning STALL on EP0 until firmware decodes the next SETUP (see tmk_core/protocol/ch555/usb_device.c).
Because the bootloader polls without setting bUX_INT_BUSY, the host can read the SET_CONFIGURATION status stage
before the bootloader decodes the request and receive that STALL. Behind a hub, split transactions delay the
status stage long enough for the bootloader to decode it. libusb-win32 avoids this because it does not send
GET_STATUS on startup.
"""
import os, re, time, errno

try:
    import ctypes
    from ctypes import wintypes as W
    CTYPES_ERROR = None
except ImportError as e:                    # e.g. Smart App Control blocks the libffi DLL of an unsigned Python
    CTYPES_ERROR = e

DRIVER_TIMEOUT = 10                         # seconds to wait for Windows to bind a driver after a device appears

CR_SUCCESS, CR_BUFFER_SMALL = 0x00, 0x1A
CM_GETIDLIST_FILTER_ENUMERATOR, CM_GETIDLIST_FILTER_PRESENT = 0x001, 0x100
CM_LOCATE_DEVNODE_NORMAL = 0
CM_DRP_HARDWAREID, CM_DRP_SERVICE, CM_DRP_LOCATION_INFORMATION, CM_DRP_LOCATION_PATHS = 0x02, 0x05, 0x0E, 0x24
DN_STARTED, DN_HAS_PROBLEM = 0x008, 0x400
INSTALL_HINT = "Install the libusb-win32 driver with Zadig (see docs/wch_isp_bootloader.md)"
REPLACE_HINT = ("Replace it with libusb-win32 in Zadig while the keyboard is in the bootloader (see "
                "docs/wch_isp_bootloader.md)")
LIBUSB0_SERVICE = "libusb0"
LIBUSB0_ETIMEDOUT = 116                     # libusb0.dll returns -116 when a transfer times out

if CTYPES_ERROR is None:
    def _fn(dll, name, restype, *argtypes):
        f = getattr(dll, name)
        f.restype, f.argtypes = restype, argtypes
        return f

    _cfgmgr = ctypes.WinDLL("cfgmgr32", use_last_error=True)
    _P, _VP = ctypes.POINTER, ctypes.c_void_p
    CM_Get_Device_ID_List_SizeW = _fn(_cfgmgr, "CM_Get_Device_ID_List_SizeW", W.DWORD, _P(W.ULONG), W.LPCWSTR,
                                      W.ULONG)
    CM_Get_Device_ID_ListW = _fn(_cfgmgr, "CM_Get_Device_ID_ListW", W.DWORD, W.LPCWSTR, W.LPWSTR, W.ULONG, W.ULONG)
    CM_Locate_DevNodeW = _fn(_cfgmgr, "CM_Locate_DevNodeW", W.DWORD, _P(W.DWORD), W.LPCWSTR, W.ULONG)
    CM_Get_DevNode_Status = _fn(_cfgmgr, "CM_Get_DevNode_Status", W.DWORD, _P(W.ULONG), _P(W.ULONG), W.DWORD,
                                W.ULONG)
    CM_Get_DevNode_Registry_PropertyW = _fn(_cfgmgr, "CM_Get_DevNode_Registry_PropertyW", W.DWORD, W.DWORD,
                                            W.ULONG, _P(W.ULONG), _VP, _P(W.ULONG), W.ULONG)

    # libusb0.dll (libusb-win32 0.1 API, lusb0_usb.h): every structure is byte-packed (pshpack1.h)
    _UB, _US, _I = ctypes.c_ubyte, ctypes.c_ushort, ctypes.c_int

    class _Packed(ctypes.Structure):
        _pack_ = 1

    class Lu0EndpointDesc(_Packed):
        _fields_ = [("bLength", _UB), ("bDescriptorType", _UB), ("bEndpointAddress", _UB), ("bmAttributes", _UB),
                    ("wMaxPacketSize", _US), ("bInterval", _UB), ("bRefresh", _UB), ("bSynchAddress", _UB),
                    ("extra", _VP), ("extralen", _I)]

    class Lu0InterfaceDesc(_Packed):
        _fields_ = [("bLength", _UB), ("bDescriptorType", _UB), ("bInterfaceNumber", _UB),
                    ("bAlternateSetting", _UB), ("bNumEndpoints", _UB), ("bInterfaceClass", _UB),
                    ("bInterfaceSubClass", _UB), ("bInterfaceProtocol", _UB), ("iInterface", _UB),
                    ("endpoint", _P(Lu0EndpointDesc)), ("extra", _VP), ("extralen", _I)]

    class Lu0Interface(_Packed):
        _fields_ = [("altsetting", _P(Lu0InterfaceDesc)), ("num_altsetting", _I)]

    class Lu0ConfigDesc(_Packed):
        _fields_ = [("bLength", _UB), ("bDescriptorType", _UB), ("wTotalLength", _US), ("bNumInterfaces", _UB),
                    ("bConfigurationValue", _UB), ("iConfiguration", _UB), ("bmAttributes", _UB),
                    ("MaxPower", _UB), ("interface", _P(Lu0Interface)), ("extra", _VP), ("extralen", _I)]

    class Lu0DeviceDesc(_Packed):
        _fields_ = [("bLength", _UB), ("bDescriptorType", _UB), ("bcdUSB", _US), ("bDeviceClass", _UB),
                    ("bDeviceSubClass", _UB), ("bDeviceProtocol", _UB), ("bMaxPacketSize0", _UB),
                    ("idVendor", _US), ("idProduct", _US), ("bcdDevice", _US), ("iManufacturer", _UB),
                    ("iProduct", _UB), ("iSerialNumber", _UB), ("bNumConfigurations", _UB)]

    class Lu0Device(_Packed):
        pass

    class Lu0Bus(_Packed):
        pass

    Lu0Device._fields_ = [("next", _P(Lu0Device)), ("prev", _P(Lu0Device)), ("filename", ctypes.c_char * 512),
                          ("bus", _P(Lu0Bus)), ("descriptor", Lu0DeviceDesc), ("config", _P(Lu0ConfigDesc)),
                          ("dev", _VP), ("devnum", _UB), ("num_children", _UB), ("children", _VP)]
    Lu0Bus._fields_ = [("next", _P(Lu0Bus)), ("prev", _P(Lu0Bus)), ("dirname", ctypes.c_char * 512),
                       ("devices", _P(Lu0Device)), ("location", ctypes.c_ulong), ("root_dev", _P(Lu0Device))]

def _need_ctypes():
    if CTYPES_ERROR is not None:
        raise SystemExit("this Python cannot load ctypes (%s), which the tools need on Windows. Smart App Control "
                         "can block the DLLs of unsigned Python builds (for example the ones uv installs): use "
                         "Python from python.org or the Microsoft Store." % CTYPES_ERROR)

def _multi_sz(buf, nchars):
    return [s for s in buf[:nchars].split("\0") if s]

# --- device lookup --------------------------------------------------------------------------------------------
def _device_ids():
    """Return instance IDs of all connected devices enumerated by the USB bus driver (including interfaces of
    composite devices)."""
    flags = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT
    while True:
        n = W.ULONG()
        r = CM_Get_Device_ID_List_SizeW(ctypes.byref(n), "USB", flags)
        if r != CR_SUCCESS:
            raise OSError("CM_Get_Device_ID_List_Size: CONFIGRET 0x%02X" % r)
        buf = ctypes.create_unicode_buffer(max(n.value, 2))
        r = CM_Get_Device_ID_ListW("USB", buf, len(buf), flags)
        if r == CR_BUFFER_SMALL:                    # a device connected between the two calls
            continue
        if r != CR_SUCCESS:
            raise OSError("CM_Get_Device_ID_List: CONFIGRET 0x%02X" % r)
        return _multi_sz(buf, len(buf))

def _locate(inst):
    """Return the devnode handle for a connected device, or None if not found."""
    devinst = W.DWORD()
    if CM_Locate_DevNodeW(ctypes.byref(devinst), inst, CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS:
        return None
    return devinst.value

def _devnode_strings(devinst, prop):
    """A string or string-list property of a device node ([] if it has none)."""
    buf = ctypes.create_unicode_buffer(1024)
    n = W.ULONG(ctypes.sizeof(buf))
    if CM_Get_DevNode_Registry_PropertyW(devinst, prop, None, buf, ctypes.byref(n), 0) != CR_SUCCESS:
        return []
    return _multi_sz(buf, n.value // 2)

def _devnode_status(devinst):
    """Return (status flags, problem code) of a device node, or (0, 0) if Windows does not report them."""
    status, problem = W.ULONG(), W.ULONG()
    if CM_Get_DevNode_Status(ctypes.byref(status), ctypes.byref(problem), devinst, 0) != CR_SUCCESS:
        return 0, 0
    return status.value, problem.value

def location(devinst, inst):
    """Return the location path of a USB devnode. This stays constant for a given physical port regardless of which
    firmware is running."""
    return (_devnode_strings(devinst, CM_DRP_LOCATION_PATHS)
            or _devnode_strings(devinst, CM_DRP_LOCATION_INFORMATION) or [inst])[0]

def usb_devices(ids=None):
    """Return a sorted list of (vid, pid, location, instance_id) for connected USB devices, filtered to ids if given.
    Includes devices without a driver."""
    _need_ctypes()
    hits = []
    for inst in _device_ids():
        # skip composite "&MI_xx" child interfaces
        m = re.match(r"USB\\VID_([0-9A-F]{4})&PID_([0-9A-F]{4})\\", inst, re.I)
        if not m:
            continue
        vidpid = (int(m.group(1), 16), int(m.group(2), 16))
        if ids is not None and vidpid not in ids:
            continue
        devinst = _locate(inst)
        if devinst is None:                         # disconnected since enumeration
            continue
        hits.append((vidpid[0], vidpid[1], location(devinst, inst), inst))
    return sorted(hits, key=lambda h: h[2])

def usb_bcd(inst):
    """Return a device's bcdDevice as 4 lowercase hex digits (from its hardware ID REV_xxxx), or "?" if
    unavailable."""
    devinst = _locate(inst)
    if devinst is not None:
        for hwid in _devnode_strings(devinst, CM_DRP_HARDWAREID):
            m = re.search(r"&REV_([0-9A-F]{4})", hwid, re.I)
            if m:
                return m.group(1).lower()
    return "?"

def _no_libusb0(devinst, inst, service):
    """Build an error message explaining why the device cannot be opened through libusb0.dll."""
    status, problem = _devnode_status(devinst)
    if service.lower() == LIBUSB0_SERVICE:
        if status & DN_HAS_PROBLEM:
            return "%s: libusb-win32 failed to start the device (problem code %d)" % (inst, problem)
        return "%s uses the libusb-win32 driver, but libusb0.dll does not list it" % inst
    if service:
        return "%s uses the %s driver instead of libusb-win32. %s" % (inst, service, REPLACE_HINT)
    if status & DN_HAS_PROBLEM:
        return "%s has no driver installed (problem code %d). %s" % (inst, problem, INSTALL_HINT)
    return "%s has no driver installed. %s" % (inst, INSTALL_HINT)

# --- transport (libusb0.dll) ----------------------------------------------------------------------------------
_lu0 = None

def _load_libusb0():
    """Load libusb0.dll from System32, where the libusb-win32 driver package installs it."""
    global _lu0
    if _lu0 is not None:
        return _lu0
    path = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32", "libusb0.dll")
    try:
        dll = ctypes.CDLL(path)
    except OSError as e:
        raise OSError("the device uses the libusb-win32 driver, but %s could not be loaded (%s). Reinstall "
                      "libusb-win32 (see docs/wch_isp_bootloader.md)." % (path, e))
    for name, restype, argtypes in (
            ("usb_init", None, ()), ("usb_find_busses", _I, ()), ("usb_find_devices", _I, ()),
            ("usb_get_busses", _P(Lu0Bus), ()), ("usb_open", _VP, (_P(Lu0Device),)), ("usb_close", _I, (_VP,)),
            ("usb_set_configuration", _I, (_VP, _I)), ("usb_claim_interface", _I, (_VP, _I)),
            ("usb_release_interface", _I, (_VP, _I)), ("usb_bulk_write", _I, (_VP, _I, _VP, _I, _I)),
            ("usb_bulk_read", _I, (_VP, _I, _VP, _I, _I)), ("usb_strerror", ctypes.c_char_p, ())):
        f = getattr(dll, name)
        f.restype, f.argtypes = restype, argtypes
    dll.usb_init()
    _lu0 = dll
    return dll

def _lu0_error(what, r):
    msg = (_lu0.usb_strerror() or b"").decode("ascii", "replace")
    return OSError(-r if r < 0 else errno.EIO, "libusb0 %s failed (%d): %s" % (what, r, msg))

class Device:
    """An open libusb0 device: the usb_dev_handle, with interface 0 claimed."""
    def __init__(self, h):
        self.h = h

def _open_libusb0(inst):
    """Open interface 0 of the device with instance ID inst via libusb0.dll and return (Device, bulk_in_ep, "libusb0"),
    or None if libusb0.dll does not list it yet. Because libusb0.dll does not expose instance IDs, the device is
    matched by VID:PID, which must be unique among devices using libusb0."""
    m = re.match(r"USB\\VID_([0-9A-F]{4})&PID_([0-9A-F]{4})\\", inst, re.I)
    vid, pid = int(m.group(1), 16), int(m.group(2), 16)
    lu0 = _load_libusb0()
    lu0.usb_find_busses()
    lu0.usb_find_devices()
    found = []
    bus = lu0.usb_get_busses()
    while bus:
        dev = bus.contents.devices
        while dev:
            d = dev.contents.descriptor
            if (d.idVendor, d.idProduct) == (vid, pid):
                found.append(dev)
            dev = dev.contents.next
        bus = bus.contents.next
    if not found:
        return None
    if len(found) > 1:
        raise OSError("libusb0 lists %d devices with USB ID %04x:%04x; expected 1" % (len(found), vid, pid))
    dev = found[0]
    eps = []
    cfg = dev.contents.config
    if cfg and cfg[0].bNumInterfaces and cfg[0].interface and cfg[0].interface[0].num_altsetting:
        alt = cfg[0].interface[0].altsetting[0]
        eps = [alt.endpoint[i].bEndpointAddress for i in range(alt.bNumEndpoints)
               if alt.endpoint[i].bEndpointAddress & 0x80 and alt.endpoint[i].bmAttributes & 3 == 2]
    if len(eps) != 1:
        raise OSError("expected one bulk IN endpoint on interface 0 of %s, found %s" % (inst, eps))
    h = lu0.usb_open(dev)
    if not h:
        raise _lu0_error("usb_open", -errno.EIO)
    # libusb0 sets the first configuration when it starts the device. If that failed, this sends it again;
    # otherwise the driver answers without a USB request.
    r = lu0.usb_set_configuration(h, cfg[0].bConfigurationValue)
    if r >= 0:
        r = lu0.usb_claim_interface(h, 0)
    if r < 0:
        err = _lu0_error("usb_set_configuration/usb_claim_interface", r)
        lu0.usb_close(h)
        raise err
    return Device(h), eps[0], "libusb0"

def open_device(inst):
    """Open interface 0 of the device with instance ID inst via libusb0.dll and return (Device, bulk_in_ep, "libusb0").
    Waits up to DRIVER_TIMEOUT seconds for Windows to start the libusb-win32 driver. Raises OSError if the device
    disconnects, uses a different driver or none, or does not expose exactly one bulk IN endpoint."""
    _need_ctypes()
    deadline = time.monotonic() + DRIVER_TIMEOUT
    while True:
        devinst = _locate(inst)
        if devinst is None:
            raise OSError("%s is no longer connected" % inst)
        service = (_devnode_strings(devinst, CM_DRP_SERVICE) or [""])[0]
        if service.lower() == LIBUSB0_SERVICE:
            status, _ = _devnode_status(devinst)
            # The device appears before the driver has started it, and libusb0.dll lists it only after the start.
            if status & DN_STARTED and not status & DN_HAS_PROBLEM:
                opened = _open_libusb0(inst)
                if opened is not None:
                    return opened
        elif service:
            # Windows won't replace a bound driver on its own, so polling can't help.
            raise OSError(_no_libusb0(devinst, inst, service))
        if time.monotonic() >= deadline:
            raise OSError(_no_libusb0(devinst, inst, service))
        time.sleep(0.1)

def close_device(dev):
    _lu0.usb_release_interface(dev.h, 0)
    _lu0.usb_close(dev.h)

def bulk(dev, ep, data=None, length=64, timeout=2000):
    """Write data to bulk endpoint ep, or read up to length bytes when data is None, with a timeout in ms. Returns
    the bytes transferred, or raises TimeoutError(errno.ETIMEDOUT, ...) on timeout."""
    if data is not None:
        buf = ctypes.create_string_buffer(bytes(data), len(data))
        r = _lu0.usb_bulk_write(dev.h, ep, buf, len(data), timeout)
    else:
        buf = ctypes.create_string_buffer(length)
        r = _lu0.usb_bulk_read(dev.h, ep, buf, length, timeout)
    if r == -LIBUSB0_ETIMEDOUT:
        raise TimeoutError(errno.ETIMEDOUT, "bulk transfer on endpoint 0x%02x timed out" % ep)
    if r < 0:
        raise _lu0_error("bulk transfer on endpoint 0x%02x" % ep, r)
    return buf.raw[:r]
