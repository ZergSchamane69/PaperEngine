"""Interactive Windows integration probe. The optional --cover opens a short opaque test window."""
import argparse
import ctypes as c
import re
from ctypes import wintypes as w
from pathlib import Path
import subprocess
import time

user = c.WinDLL("user32", use_last_error=True)
gdi = c.WinDLL("gdi32", use_last_error=True)
def api(dll, name, result, *args):
    fn = getattr(dll, name)
    fn.restype, fn.argtypes = result, list(args)
    return fn

ptr = c.c_void_p
find = api(user, "FindWindowW", ptr, w.LPCWSTR, w.LPCWSTR)
ancestor = api(user, "GetAncestor", ptr, ptr, w.UINT)
at = api(user, "WindowFromPoint", ptr, w.POINT)
pid_of = api(user, "GetWindowThreadProcessId", w.DWORD, ptr, c.POINTER(w.DWORD))
window_rect = api(user, "GetWindowRect", w.BOOL, ptr, c.POINTER(w.RECT))
class_name = api(user, "GetClassNameW", c.c_int, ptr, w.LPWSTR, c.c_int)
post = api(user, "PostMessageW", w.BOOL, ptr, w.UINT, w.WPARAM, w.LPARAM)
get_dc = api(user, "GetDC", ptr, ptr)
release_dc = api(user, "ReleaseDC", c.c_int, ptr, ptr)
mem_dc = api(gdi, "CreateCompatibleDC", ptr, ptr)
del_dc = api(gdi, "DeleteDC", w.BOOL, ptr)
select = api(gdi, "SelectObject", ptr, ptr, ptr)
delete = api(gdi, "DeleteObject", w.BOOL, ptr)
dib = api(gdi, "CreateDIBSection", ptr, ptr, ptr, w.UINT, c.POINTER(ptr), ptr, w.DWORD)
copy = api(gdi, "BitBlt", w.BOOL, ptr, c.c_int, c.c_int, c.c_int, c.c_int, ptr, c.c_int, c.c_int, w.DWORD)
flush = api(gdi, "GdiFlush", w.BOOL)
enum_callback = c.WINFUNCTYPE(w.BOOL, ptr, w.LPARAM)
enum_children = api(user, "EnumChildWindows", w.BOOL, ptr, enum_callback, w.LPARAM)
enum_windows = api(user, "EnumWindows", w.BOOL, enum_callback, w.LPARAM)
create = api(user, "CreateWindowExW", ptr, w.DWORD, w.LPCWSTR, w.LPCWSTR, w.DWORD,
             c.c_int, c.c_int, c.c_int, c.c_int, ptr, ptr, ptr, ptr)
position = api(user, "SetWindowPos", w.BOOL, ptr, ptr, c.c_int, c.c_int, c.c_int, c.c_int, w.UINT)
destroy = api(user, "DestroyWindow", w.BOOL, ptr)
kernel = c.WinDLL("kernel32", use_last_error=True)
open_process = api(kernel, "OpenProcess", ptr, w.DWORD, w.BOOL, w.DWORD)
close_handle = api(kernel, "CloseHandle", w.BOOL, ptr)
gui_count = api(user, "GetGuiResources", w.DWORD, ptr, w.DWORD)

def gui_resources(process_id):
    handle = open_process(0x0400, False, process_id)
    if not handle:
        raise c.WinError(c.get_last_error())
    try:
        return gui_count(handle, 0), gui_count(handle, 1)
    finally:
        close_handle(handle)

def name(hwnd):
    buf = c.create_unicode_buffer(100)
    class_name(hwnd, buf, len(buf))
    return buf.value

def view_windows(process_id):
    views = []
    @enum_callback
    def child(hwnd, _):
        p = w.DWORD()
        pid_of(hwnd, c.byref(p))
        if p.value == process_id and name(hwnd) == "PaperEngine.Spanning.View":
            box = w.RECT()
            if window_rect(hwnd, c.byref(box)):
                views.append(((box.left, box.top, box.right, box.bottom), hwnd))
        return True
    @enum_callback
    def top(hwnd, _):
        if name(hwnd) in ("Progman", "WorkerW"):
            enum_children(hwnd, child, 0)
        return True
    enum_windows(top, 0)
    return views

def surfaces(process_id):
    return [rect for rect, _ in view_windows(process_id)]


def sample(rects):
    # Read only patches whose corners and centre hit the shell. Return glyph masks, never screenshots.
    import struct
    width, height = 64, 96
    info = struct.pack("<IiiHHIIiiII", 40, width, -height, 1, 32, 0, 0, 0, 0, 0, 0)
    screen = get_dc(None)
    dc = mem_dc(screen)
    bits = ptr()
    bmp = dib(screen, info, 0, c.byref(bits), None, 0)
    if not bmp:
        raise c.WinError(c.get_last_error())
    old = select(dc, bmp)
    result = {}
    try:
        for rect in rects:
            left, top, right, bottom = rect
            for a in range(1, 9):
                for b in range(1, 9):
                    x = left + (right-left-width)*a//9
                    y = top + (bottom-top-height)*b//9
                    points = ((0,0),(width-1,0),(32,48),(0,height-1),(width-1,height-1))
                    if any(name(ancestor(at(w.POINT(x+i, y+j)), 2)) not in ("Progman","WorkerW") for i,j in points):
                        continue
                    if not copy(dc, 0,0,width,height,screen,x,y,0x40CC0020):
                        continue
                    flush()
                    rgb = memoryview(c.string_at(bits.value,width*height*4)).cast("I")
                    background = sum((v & 0xffffff) == 0x09131b for v in rgb)
                    if background > len(rgb)*0.6:
                        result[rect,x,y] = bytes((v >> 8 & 255) > 80 and (v >> 8 & 255) > (v >> 16 & 255)*1.6
                                                 for v in rgb)
    finally:
        select(dc,old)
        delete(bmp)
        del_dc(dc)
        release_dc(None,screen)
    return result

def run(exe, cover):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    if find("PaperEngine.Spanning.Controller", None):
        raise RuntimeError("Close the existing instance before this test")
    log = exe.parent / f"desktop-probe-{time.time_ns()}.log"
    process = subprocess.Popen([str(exe),"--seconds","40","--log",str(log)])
    def wait_log(text, count=1):
        end = time.monotonic()+8
        while time.monotonic()<end and process.poll() is None:
            lines = log.read_text(encoding="utf8").splitlines() if log.exists() else []
            hits = [line for line in lines if text in line]
            if len(hits)>=count:
                return hits[-1]
            time.sleep(0.08)
        raise RuntimeError(f"Missing {text!r}, see {log}")
    try:
        ready = wait_log("ready mode=wallpaper")
        print(ready)
        controller = find("PaperEngine.Spanning.Controller", None)
        owned = w.DWORD()
        pid_of(controller, c.byref(owned))
        if owned.value != process.pid:
            raise RuntimeError("Unexpected controller owner")
        rects = sorted(surfaces(process.pid))
        expected = int(re.search(r"views=(\d+)", ready).group(1))
        if len(rects) != expected or len(rects) != len(set(rects)):
            raise RuntimeError("Missing or overlapping duplicate shell views")
        time.sleep(.4)
        before = sample(rects)
        time.sleep(.32)
        after = sample(rects)
        for rect in rects:
            keys = [k for k in before.keys() & after.keys() if k[0]==rect]
            changed = sum(sum(a!=b for a,b in zip(before[k],after[k])) for k in keys)
            print(f"{rect}: desktop patches with expected background={len(keys)}, changed glyph pixels={changed}")
        baseline = gui_resources(process.pid)
        if not post(controller,0x007e,32,0):  # WM_DISPLAYCHANGE, real topology stays intact
            raise c.WinError(c.get_last_error())
        print("Display notification:", wait_log("ready mode=wallpaper",2))
        restart_message = api(user,"RegisterWindowMessageW",w.UINT,w.LPCWSTR)("TaskbarCreated")
        post(controller,restart_message,0,0)
        print("Shell notification:", wait_log("ready mode=wallpaper",3))
        if sorted(surfaces(process.pid)) != rects:
            raise RuntimeError("Shell children changed after rebuilding the same topology")
        print("Process GDI/USER objects before and after two rebuilds:", baseline, gui_resources(process.pid))
        if cover:
            left,top = min(r[0] for r in rects),min(r[1] for r in rects)
            width,height = max(r[2] for r in rects)-left,max(r[3] for r in rects)-top
            popup = create(0x08000000,"STATIC","PaperEngine fullscreen test",0x80000000,
                           left,top,width,height,None,None,None,None)
            if not popup:
                raise c.WinError(c.get_last_error())
            try:
                if not position(popup,-1,left,top,width,height,0x0050):
                    raise c.WinError(c.get_last_error())
                print("Covered:", wait_log("state=paused"))
                time.sleep(.4)
            finally:
                destroy(popup)
            print("Uncovered:", wait_log("state=running"))
    finally:
        if process.poll() is None:
            subprocess.run([str(exe),"--stop"],check=True)
        if process.wait(timeout=8):
            raise RuntimeError(f"PaperEngine failed, see {log}")
    print("Log:",log)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe",type=Path)
    parser.add_argument("--cover",action="store_true")
    args = parser.parse_args()
    run(args.exe.resolve(),args.cover)
