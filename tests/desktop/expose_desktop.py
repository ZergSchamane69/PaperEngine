"""Temporarily minimize windows that cover an entire PaperEngine output."""
import argparse
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import time

from cover_windows import MonitorInfo
from desktop_probe import api, enum_callback, enum_windows, name, pid_of, ptr, surfaces, user


class Placement(c.Structure):
    _fields_ = [("length", w.UINT), ("flags", w.UINT), ("show", w.UINT),
                ("minimum", w.POINT), ("maximum", w.POINT), ("normal", w.RECT)]


def expose(pid, folder, duration):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    locate = api(user, "MonitorFromRect", ptr, c.POINTER(w.RECT), w.DWORD)
    info = api(user, "GetMonitorInfoW", w.BOOL, ptr, c.POINTER(MonitorInfo))
    visible = api(user, "IsWindowVisible", w.BOOL, ptr)
    minimized = api(user, "IsIconic", w.BOOL, ptr)
    style = api(user, "GetWindowLongPtrW", c.c_ssize_t, ptr, c.c_int)
    get = api(user, "GetWindowPlacement", w.BOOL, ptr, c.POINTER(Placement))
    set_placement = api(user, "SetWindowPlacement", w.BOOL, ptr, c.POINTER(Placement))
    show = api(user, "ShowWindowAsync", w.BOOL, ptr, c.c_int)
    attribute = api(c.WinDLL("dwmapi"), "DwmGetWindowAttribute", c.c_long, ptr, w.DWORD, ptr, w.DWORD)
    areas = []
    saved = []

    def owner(hwnd):
        value = w.DWORD()
        pid_of(hwnd, c.byref(value))
        return value.value

    @enum_callback
    def visit(hwnd, _):
        process = owner(hwnd)
        if (not process or process == pid or not visible(hwnd) or minimized(hwnd)
                or style(hwnd, -20) & (0x80000 | 0x20 | 0x80)
                or name(hwnd) in ("Progman", "WorkerW")):
            return True
        cloak = w.DWORD()
        frame = w.RECT()
        if (attribute(hwnd, 14, c.byref(cloak), c.sizeof(cloak)) or cloak.value
                or attribute(hwnd, 9, c.byref(frame), c.sizeof(frame))):
            return True
        if any(frame.left <= area.left and frame.top <= area.top and
               frame.right >= area.right and frame.bottom >= area.bottom for area in areas):
            placement = Placement()
            placement.length = c.sizeof(placement)
            if get(hwnd, c.byref(placement)) and show(hwnd, 6):
                saved.append((hwnd, process, placement))
        return True

    for bounds in surfaces(pid):
        monitor = MonitorInfo()
        monitor.size = c.sizeof(monitor)
        if not info(locate(c.byref(w.RECT(*bounds)), 0), c.byref(monitor)):
            raise c.WinError(c.get_last_error())
        areas.append(monitor.work)
    if not areas:
        raise RuntimeError("No monitor output found")
    try:
        enum_windows(visit, 0)
        time.sleep(.15)
        for hwnd, process, _ in saved:
            if owner(hwnd) == process and visible(hwnd) and not minimized(hwnd):
                show(hwnd, 11)  # SW_FORCEMINIMIZE for windows owned by a different thread
        time.sleep(.15)
        minimized_count = sum(owner(hwnd) == process and minimized(hwnd)
                              for hwnd, process, _ in saved)
        (folder / "expose.ready").write_text(f"{minimized_count}/{len(saved)}", encoding="ascii")
        deadline = time.monotonic() + duration
        while time.monotonic() < deadline and not (folder / "expose.stop").exists():
            time.sleep(.05)
    finally:
        for hwnd, process, placement in saved:
            if owner(hwnd) == process and minimized(hwnd):
                set_placement(hwnd, c.byref(placement))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pid", type=int)
    parser.add_argument("folder", type=Path)
    parser.add_argument("duration", type=int)
    args = parser.parse_args()
    expose(args.pid, args.folder, args.duration)
