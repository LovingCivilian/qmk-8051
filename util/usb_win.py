# SPDX-License-Identifier: GPL-2.0-or-later
"""Windows USB access for wch_isp.py, evision_wch_switch.py, and hid_win.py, including devices without a HID
interface. On Windows, wch_isp.py loads this module in place of its Linux sysfs/usbfs functions (same names and return
values). Device enumeration uses cfgmgr32 and bulk transfers use winusb.dll, both via standard-library ctypes. Bulk
transfers require the WinUSB driver, which can be installed with Zadig or with qmk_driver_installer and
util/drivers.txt.

A device that uses the libusb-win32 driver (service libusb0, installed with Zadig) is opened through libusb0.dll
instead. Some WCH bootloaders cannot be started by WinUSB (problem code 10): while starting a device, KMDF sends
GET_STATUS and then SET_CONFIGURATION. The bootloader stalls GET_STATUS, and the CH555 keeps answering STALL on EP0
until its firmware has decoded the next SETUP (see tmk_core/protocol/ch555/usb_device.c). The bootloader polls and
does not set bUX_INT_BUSY, so the host can read the status stage of SET_CONFIGURATION before the bootloader decodes
the request, and gets that STALL. libusb-win32 sends no GET_STATUS when it starts a device.
"""
import os, re, time, errno, uuid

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
CM_GET_DEVICE_INTERFACE_LIST_PRESENT = 0
CM_DRP_HARDWAREID, CM_DRP_SERVICE, CM_DRP_LOCATION_INFORMATION, CM_DRP_LOCATION_PATHS = 0x02, 0x05, 0x0E, 0x24
DN_STARTED, DN_HAS_PROBLEM = 0x008, 0x400
GUID_DEVINTERFACE_USB_DEVICE = "a5dcbf10-6530-11d2-901f-00c04fb951ed"
GENERIC_READ_WRITE = 0xC0000000
FILE_SHARE_READ_WRITE = 3
OPEN_EXISTING = 3
FILE_ATTRIBUTE_NORMAL, FILE_FLAG_OVERLAPPED = 0x80, 0x40000000
PIPE_TRANSFER_TIMEOUT = 0x03
USB_CONFIGURATION_DESCRIPTOR_TYPE, USB_INTERFACE_DESCRIPTOR_TYPE, USB_ENDPOINT_DESCRIPTOR_TYPE = 2, 4, 5
ERROR_SEM_TIMEOUT = 121
INSTALL_HINT = ("Install the WinUSB driver using Zadig, or qmk_driver_installer with util/drivers.txt (see "
                "docs/wch_isp_bootloader.md). If WinUSB fails to start the device (problem code 10), install "
                "libusb-win32 with Zadig instead")
LIBUSB0_SERVICE = "libusb0"
LIBUSB0_ETIMEDOUT = 116                     # libusb0.dll returns -116 when a transfer times out

if CTYPES_ERROR is None:
    class GUID(ctypes.Structure):
        _fields_ = [("Data1", W.DWORD), ("Data2", W.WORD), ("Data3", W.WORD), ("Data4", ctypes.c_ubyte * 8)]

    def _fn(dll, name, restype, *argtypes):
        f = getattr(dll, name)
        f.restype, f.argtypes = restype, argtypes
        return f

    _cfgmgr, _winusb, _kernel = (ctypes.WinDLL(n, use_last_error=True) for n in ("cfgmgr32", "winusb", "kernel32"))
    _P, _VP = ctypes.POINTER, ctypes.c_void_p
    CM_Get_Device_ID_List_SizeW = _fn(_cfgmgr, "CM_Get_Device_ID_List_SizeW", W.DWORD, _P(W.ULONG), W.LPCWSTR,
                                      W.ULONG)
    CM_Get_Device_ID_ListW = _fn(_cfgmgr, "CM_Get_Device_ID_ListW", W.DWORD, W.LPCWSTR, W.LPWSTR, W.ULONG, W.ULONG)
    CM_Locate_DevNodeW = _fn(_cfgmgr, "CM_Locate_DevNodeW", W.DWORD, _P(W.DWORD), W.LPCWSTR, W.ULONG)
    CM_Get_DevNode_Status = _fn(_cfgmgr, "CM_Get_DevNode_Status", W.DWORD, _P(W.ULONG), _P(W.ULONG), W.DWORD,
                                W.ULONG)
    CM_Get_DevNode_Registry_PropertyW = _fn(_cfgmgr, "CM_Get_DevNode_Registry_PropertyW", W.DWORD, W.DWORD,
                                            W.ULONG, _P(W.ULONG), _VP, _P(W.ULONG), W.ULONG)
    CM_Get_Device_Interface_List_SizeW = _fn(_cfgmgr, "CM_Get_Device_Interface_List_SizeW", W.DWORD, _P(W.ULONG),
                                             _P(GUID), W.LPCWSTR, W.ULONG)
    CM_Get_Device_Interface_ListW = _fn(_cfgmgr, "CM_Get_Device_Interface_ListW", W.DWORD, _P(GUID), W.LPCWSTR,
                                        W.LPWSTR, W.ULONG, W.ULONG)
    WinUsb_Initialize = _fn(_winusb, "WinUsb_Initialize", W.BOOL, W.HANDLE, _P(_VP))
    WinUsb_Free = _fn(_winusb, "WinUsb_Free", W.BOOL, _VP)
    WinUsb_GetDescriptor = _fn(_winusb, "WinUsb_GetDescriptor", W.BOOL, _VP, ctypes.c_ubyte, ctypes.c_ubyte,
                               W.USHORT, _VP, W.ULONG, _P(W.ULONG))
    WinUsb_SetPipePolicy = _fn(_winusb, "WinUsb_SetPipePolicy", W.BOOL, _VP, ctypes.c_ubyte, W.ULONG, W.ULONG, _VP)
    WinUsb_WritePipe = _fn(_winusb, "WinUsb_WritePipe", W.BOOL, _VP, ctypes.c_ubyte, _VP, W.ULONG, _P(W.ULONG), _VP)
    WinUsb_ReadPipe = _fn(_winusb, "WinUsb_ReadPipe", W.BOOL, _VP, ctypes.c_ubyte, _VP, W.ULONG, _P(W.ULONG), _VP)
    CreateFileW = _fn(_kernel, "CreateFileW", W.HANDLE, W.LPCWSTR, W.DWORD, W.DWORD, _VP, W.DWORD, W.DWORD,
                      W.HANDLE)
    CloseHandle = _fn(_kernel, "CloseHandle", W.BOOL, W.HANDLE)
    INVALID_HANDLE = W.HANDLE(-1).value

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

def _device_paths(inst):
    """Return the device's GUID_DEVINTERFACE_USB_DEVICE interface paths, which the USB hub registers for every
    device. For non-composite devices, opening a path with CreateFile reaches the function driver (WinUSB), as in
    libusb. WinUSB's DeviceInterfaceGUIDs interface is not used because qmk_driver_installer writes the GUID without
    braces, causing WinUSB not to register an interface."""
    guid = GUID.from_buffer_copy(uuid.UUID(GUID_DEVINTERFACE_USB_DEVICE).bytes_le)
    n = W.ULONG()
    if CM_Get_Device_Interface_List_SizeW(ctypes.byref(n), ctypes.byref(guid), inst,
                                          CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS:
        return []
    buf = ctypes.create_unicode_buffer(max(n.value, 2))
    if CM_Get_Device_Interface_ListW(ctypes.byref(guid), inst, buf, len(buf),
                                     CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS:
        return []
    return _multi_sz(buf, len(buf))

def _no_winusb(devinst, inst, service):
    """Build an error message explaining why the device cannot be opened with WinUSB."""
    status, problem = W.ULONG(), W.ULONG()
    if service.lower() == LIBUSB0_SERVICE:
        status, problem = _devnode_status(devinst)
        if status & DN_HAS_PROBLEM:
            return "%s: the libusb0 driver failed to start the device (problem code %d)" % (inst, problem)
        return "%s uses the libusb0 driver, but libusb0.dll does not list it" % inst
    if service:
        return "%s uses the %s driver instead of WinUSB. %s" % (inst, service, INSTALL_HINT)
    if CM_Get_DevNode_Status(ctypes.byref(status), ctypes.byref(problem), devinst, 0) == CR_SUCCESS and \
            status.value & DN_HAS_PROBLEM:
        return "%s has no driver installed (problem code %d). %s" % (inst, problem.value, INSTALL_HINT)
    return "%s has no driver installed. %s" % (inst, INSTALL_HINT)

def _bulk_in(desc):
    """Return the bulk IN endpoint addresses for interface 0, alt setting 0, parsed from a raw configuration
    descriptor."""
    eps, i, iface0 = [], 0, False
    while i + 4 <= len(desc) and desc[i] >= 2:
        if desc[i + 1] == USB_INTERFACE_DESCRIPTOR_TYPE:
            iface0 = desc[i + 2] == 0 and desc[i + 3] == 0
        elif desc[i + 1] == USB_ENDPOINT_DESCRIPTOR_TYPE and iface0 and desc[i + 2] & 0x80 and desc[i + 3] & 3 == 2:
            eps.append(desc[i + 2])
        i += desc[i]
    return eps

# --- transport ------------------------------------------------------------------------------------------------
class Device:
    """An open WinUSB device, holding the file handle, interface 0 WinUSB handle, and per-pipe timeout cache."""
    def __init__(self, h, usb):
        self.h, self.usb, self.timeouts = h, usb, {}

def open_device(inst):
    """Open interface 0 of the device with instance ID inst and return (Device, bulk_in_ep, "WinUSB"), or
    (Libusb0Device, bulk_in_ep, "libusb0") if the device uses libusb-win32. Raises OSError if the device disconnects,
    uses neither driver, or does not expose exactly one bulk IN endpoint."""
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
        paths = _device_paths(inst) if service.lower() == "winusb" else []
        if paths:
            break
        if time.monotonic() >= deadline:
            if service.lower() == "winusb":
                raise OSError("%s uses WinUSB but has no device interface" % inst)
            raise OSError(_no_winusb(devinst, inst, service))
        time.sleep(0.1)
    h = CreateFileW(paths[0], GENERIC_READ_WRITE, FILE_SHARE_READ_WRITE, None, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, None)
    if h in (None, INVALID_HANDLE):
        raise ctypes.WinError(ctypes.get_last_error())
    usb = _VP()
    if not WinUsb_Initialize(h, ctypes.byref(usb)):
        err = ctypes.get_last_error()
        CloseHandle(h)
        raise ctypes.WinError(err)
    dev = Device(h, usb)
    desc, n = ctypes.create_string_buffer(255), W.ULONG()
    eps = []
    if WinUsb_GetDescriptor(usb, USB_CONFIGURATION_DESCRIPTOR_TYPE, 0, 0, desc, len(desc), ctypes.byref(n)):
        eps = _bulk_in(desc.raw[:n.value])
    if len(eps) != 1:
        close_device(dev)
        raise OSError("expected one bulk IN endpoint on interface 0 of %s, found %s" % (inst, eps))
    return dev, eps[0], "WinUSB"

def close_device(dev):
    if isinstance(dev, Libusb0Device):
        _lu0.usb_release_interface(dev.h, 0)
        _lu0.usb_close(dev.h)
        return
    WinUsb_Free(dev.usb)
    CloseHandle(dev.h)

def bulk(dev, ep, data=None, length=64, timeout=2000):
    """Write data to bulk endpoint ep, or read up to length bytes when data is None, with a timeout in ms. Returns
    the bytes transferred, or raises TimeoutError(errno.ETIMEDOUT, ...) on timeout."""
    if isinstance(dev, Libusb0Device):
        return _bulk_libusb0(dev, ep, data, length, timeout)
    if dev.timeouts.get(ep) != timeout:
        t = W.ULONG(timeout)
        if not WinUsb_SetPipePolicy(dev.usb, ep, PIPE_TRANSFER_TIMEOUT, ctypes.sizeof(t), ctypes.byref(t)):
            raise ctypes.WinError(ctypes.get_last_error())
        dev.timeouts[ep] = timeout
    n = W.ULONG()
    if data is not None:
        buf = ctypes.create_string_buffer(bytes(data), len(data))
        ok = WinUsb_WritePipe(dev.usb, ep, buf, len(data), ctypes.byref(n), None)
    else:
        buf = ctypes.create_string_buffer(length)
        ok = WinUsb_ReadPipe(dev.usb, ep, buf, length, ctypes.byref(n), None)
    if not ok:
        err = ctypes.get_last_error()
        if err == ERROR_SEM_TIMEOUT:
            raise TimeoutError(errno.ETIMEDOUT, "bulk transfer on endpoint 0x%02x timed out" % ep)
        raise ctypes.WinError(err)
    return buf.raw[:n.value]

# --- libusb-win32 (libusb0.dll) -------------------------------------------------------------------------------
_lu0 = None

def _devnode_status(devinst):
    """Return (status flags, problem code) of a device node, or (0, 0) if Windows does not report them."""
    status, problem = W.ULONG(), W.ULONG()
    if CM_Get_DevNode_Status(ctypes.byref(status), ctypes.byref(problem), devinst, 0) != CR_SUCCESS:
        return 0, 0
    return status.value, problem.value

def _load_libusb0():
    """Load libusb0.dll from System32, where Zadig's libusb-win32 driver package installs it."""
    global _lu0
    if _lu0 is not None:
        return _lu0
    path = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32", "libusb0.dll")
    try:
        dll = ctypes.CDLL(path)
    except OSError as e:
        raise OSError("the device uses the libusb0 driver, but %s cannot be loaded (%s). Install libusb-win32 "
                      "with Zadig again." % (path, e))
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

class Libusb0Device:
    """An open libusb0 device: the usb_dev_handle, with interface 0 claimed."""
    def __init__(self, h):
        self.h = h

def _open_libusb0(inst):
    """Open interface 0 of the device with instance ID inst through libusb0.dll and return (Libusb0Device,
    bulk_in_ep, "libusb0"), or None if libusb0.dll does not list the device yet. libusb0.dll does not know instance
    IDs, so the device is found by its VID:PID, which must be unique among the devices that use libusb0."""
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
    return Libusb0Device(h), eps[0], "libusb0"

def _bulk_libusb0(dev, ep, data, length, timeout):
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
