"""Bounded Win32 occluder for wallpaper measurements. Leaves the foreground application active."""
import argparse
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import time

from desktop_probe import api, create, destroy, position, ptr, surfaces, user


class MonitorInfo(c.Structure):
    _fields_ = [("size",w.DWORD),("monitor",w.RECT),("work",w.RECT),("flags",w.DWORD)]


def cover(pid,mode,folder,timeout):
    api(user,"SetProcessDpiAwarenessContext",w.BOOL,ptr)(-4)
    from_rect = api(user,"MonitorFromRect",ptr,c.POINTER(w.RECT),w.DWORD)
    info = api(user,"GetMonitorInfoW",w.BOOL,ptr,c.POINTER(MonitorInfo))
    peek = api(user,"PeekMessageW",w.BOOL,c.POINTER(w.MSG),ptr,w.UINT,w.UINT,w.UINT)
    dispatch = api(user,"DispatchMessageW",c.c_ssize_t,c.POINTER(w.MSG))
    dwm = c.WinDLL("dwmapi")
    flush = api(dwm,"DwmFlush",c.c_long)
    attribute = api(dwm,"DwmGetWindowAttribute",c.c_long,ptr,w.DWORD,ptr,w.DWORD)
    windows = []
    measured = []
    try:
        for bounds in surfaces(pid):
            monitor = MonitorInfo()
            monitor.size = c.sizeof(monitor)
            if not info(from_rect(c.byref(w.RECT(*bounds)),0),c.byref(monitor)):
                raise c.WinError(c.get_last_error())
            if mode=="fullscreen" and not monitor.flags & 1:
                continue
            r = monitor.monitor if mode=="fullscreen" else monitor.work
            x,y,width,height = r.left,r.top,r.right-r.left,r.bottom-r.top
            style = 0x80000005  # WS_POPUP and SS_GRAYRECT
            if mode=="covered":
                style |= 0x00c00000  # A captioned application window per work area
            hwnd = create(0x08000000,"STATIC","PaperEngine – Verdeckungstest",style,
                          x,y,width,height,None,None,None,None)
            if not hwnd:
                raise c.WinError(c.get_last_error())
            windows.append(hwnd)
            for attempt in range(3):
                if not position(hwnd,-1,x,y,width,height,0x0050):
                    raise c.WinError(c.get_last_error())
                flush()
                frame = w.RECT()
                if attribute(hwnd,9,c.byref(frame),c.sizeof(frame)) < 0:  # DWMWA_EXTENDED_FRAME_BOUNDS
                    raise RuntimeError("DWM frame measurement failed")
                edges = (frame.left,frame.top,frame.right,frame.bottom)
                measured.append(f"target={r.left},{r.top},{r.right},{r.bottom} frame={edges}")
                left,top = max(0,frame.left-r.left),max(0,frame.top-r.top)
                right,bottom = max(0,r.right-frame.right),max(0,r.bottom-frame.bottom)
                if not any((left,top,right,bottom)):
                    break
                x,y = x-left,y-top
                width,height = width+left+right,height+top+bottom
            else:
                raise RuntimeError("Window does not cover the target: " + measured[-1])
        if not windows:
            raise RuntimeError("No desktop viewport to cover")
        (folder/"cover.ready").write_text("\n".join(measured),encoding="ascii")
        deadline = time.monotonic()+timeout
        while time.monotonic()<deadline and not (folder/"cover.stop").exists():
            message = w.MSG()
            while peek(c.byref(message),None,0,0,1):
                dispatch(c.byref(message))
            time.sleep(.05)
    finally:
        (folder/"cover-bounds.txt").write_text("\n".join(measured),encoding="ascii")
        for hwnd in windows:
            destroy(hwnd)


if __name__=="__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pid",type=int)
    parser.add_argument("mode",choices=("covered","fullscreen"))
    parser.add_argument("folder",type=Path)
    parser.add_argument("timeout",type=int)
    args=parser.parse_args()
    cover(args.pid,args.mode,args.folder,args.timeout)

