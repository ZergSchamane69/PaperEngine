"""Validate a running test PID without changing Windows display settings."""
import argparse
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import time
from desktop_probe import api, find, gui_resources, pid_of, post, ptr, sample, user, view_windows


def wait_for(check, seconds=10):
    end = time.monotonic()+seconds
    while time.monotonic() < end:
        value = check()
        if value:
            return value
        time.sleep(.05)
    raise RuntimeError("Timed out waiting for " + check.__name__)


def active_targets():
    sizes = api(user, "GetDisplayConfigBufferSizes", w.LONG, w.UINT, ptr, ptr)
    query = api(user, "QueryDisplayConfig", w.LONG, w.UINT, ptr, ptr, ptr, ptr, ptr)
    paths, modes = w.UINT(), w.UINT()
    # QDC_ONLY_ACTIVE_PATHS. The query returns actual path count; buffer sizes are upper bounds.
    status = sizes(2, c.byref(paths), c.byref(modes))
    if not status:
        # Opaque output buffers; only the returned count is needed. Both SDK records fit in 128 bytes.
        path_buffer = c.create_string_buffer(max(1,paths.value)*128)
        mode_buffer = c.create_string_buffer(max(1,modes.value)*128)
        status = query(2,c.byref(paths),path_buffer,c.byref(modes),mode_buffer,None)
    if status==122:  # changed between size and data query
        return None
    if status: raise c.WinError(status)
    return paths.value


def verify(pid, log, mode):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, c.c_void_p)(-4)
    controller = find("PaperEngine.Spanning.Controller", None)
    owner = w.DWORD()
    pid_of(controller, c.byref(owner))
    if owner.value != pid:
        raise RuntimeError("Wrong controller")
    def ready():
        return sum("ready mode=wallpaper" in line for line in log.read_text(encoding="utf8").splitlines())
    initial = dict(view_windows(pid))
    if not initial:
        raise RuntimeError("No wallpaper children")
    if mode == "hotplug":
        count = active_targets()
        if count is None or count!=len(initial) or count<2:
            raise RuntimeError("Hotplug probe needs independent extended displays")
        previous = None
        detached = False
        stable = 0
        end = time.monotonic()+300
        while time.monotonic()<end:
            active = active_targets()
            children = view_windows(pid)
            views = dict(children)
            state = (active,len(children))
            if state!=previous:
                print(time.strftime("%H:%M:%S"), "active paths / shell views", state, sorted(children), flush=True)
                previous = state
            if state==(count-1,count-1) and len(views)==count-1: detached=True
            restored = detached and state==(count,count) and views.keys()==initial.keys()
            stable = stable+1 if restored else 0
            if stable>=3:
                print("Restored original rectangles under Explorer, PID",pid,sorted(children),flush=True)
                return
            time.sleep(.2)
        raise RuntimeError("No complete physical detach/restore observed")
    elif mode == "synthetic":
        for idx in range(8):
            count = ready()
            if not post(controller,0x7e,32,0):
                raise c.WinError(c.get_last_error())
            wait_for(lambda: ready()>count)
            if dict(view_windows(pid)) != initial:
                raise RuntimeError("Unchanged display notification replaced windows")
        rect, hwnd = next(iter(initial.items()))
        count = ready()
        if not post(hwnd,0x10,0,0):  # WM_CLOSE, only a PaperEngine child of the verified PID
            raise c.WinError(c.get_last_error())
        wait_for(lambda: ready()>count)
        remaining = dict(view_windows(pid))
        if remaining.keys() != initial.keys() or remaining[rect] == hwnd:
            raise RuntimeError("Affected child did not recover")
        if any(remaining[r] != initial[r] for r in remaining if r != rect):
            raise RuntimeError("Unaffected child replaced")
        print(f"8 unchanged snapshots; 1 child recovered; {len(initial)-1} other HWNDs retained")
    elif mode == "freeze":
        if not post(controller,0x800a,1,0):  # Command::pause
            raise c.WinError(c.get_last_error())
        try:
            time.sleep(.25)
            rect = max(initial,key=lambda r:(r[2]-r[0])*(r[3]-r[1]))
            before = sample([rect])
            count = ready()
            post(initial[rect],0x10,0,0)
            wait_for(lambda: ready()>count)
            time.sleep(.2)
            after = sample([rect])
            keys = before.keys() & after.keys()
            if not keys or not any(1 in before[k] for k in keys):
                raise RuntimeError("No visible frozen glyphs to compare")
            changed = sum(sum(a!=b for a,b in zip(before[k],after[k])) for k in keys)
            print(f"Reconstructed paused viewport: {len(keys)} patches, {changed} changed glyph pixels")
            if changed:
                raise RuntimeError("Frozen scene shifted during reconstruction")
        finally:
            post(controller,0x800a,2,0)  # Command::resume
    elif mode == "churn":
        print("cycle,gdi,user,views")
        for cycle in range(13):
            current = dict(view_windows(pid))
            if current.keys() != initial.keys():
                raise RuntimeError("Unexpected live topology")
            gdi_count,user_count = gui_resources(pid)
            print(f"{cycle},{gdi_count},{user_count},{len(current)}")
            if cycle==12:
                break
            rect = sorted(current)[cycle % len(current)]
            count = ready()
            post(current[rect],0x10,0,0)
            wait_for(lambda: ready()>count)
            restored = dict(view_windows(pid))
            if restored.keys()!=initial.keys() or restored[rect]==current[rect]:
                raise RuntimeError("Failed to reconstruct the chosen output")
            if any(restored[r]!=current[r] for r in restored if r!=rect):
                raise RuntimeError("Replaced a healthy output")
            time.sleep(.15)
    elif mode == "pixels":
        before = sample(initial)
        time.sleep(.35)
        after = sample(initial)
        for rect in initial:
            patches = [k for k in before.keys() & after.keys() if k[0] == rect]
            changed = sum(sum(a!=b for a,b in zip(before[k],after[k])) for k in patches)
            print(f"{rect} patches={len(patches)} changed={changed}",flush=True)
            if not changed:
                raise RuntimeError("Moving wallpaper could not be observed on this display")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pid",type=int)
    parser.add_argument("log",type=Path)
    parser.add_argument("mode",choices=["synthetic","pixels","churn","freeze","hotplug"])
    args=parser.parse_args()
    verify(args.pid,args.log,args.mode)

