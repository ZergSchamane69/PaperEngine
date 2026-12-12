"""Sample a single wallpaper process for a sustained interval, including per-minute frame distributions."""
import argparse
import csv
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import re
import subprocess
import time

from desktop_probe import api, kernel, user, open_process, close_handle, gui_count, find, pid_of


class Memory(c.Structure):
    _fields_ = [("size", w.DWORD), ("faults", w.DWORD)] + [
        (name, c.c_size_t) for name in ("peak_ws", "ws", "peak_paged", "paged", "peak_nonpaged",
                                       "nonpaged", "commit", "peak_commit", "private")]


get_memory = api(kernel, "K32GetProcessMemoryInfo", w.BOOL, c.c_void_p, c.POINTER(Memory), w.DWORD)
get_handles = api(kernel, "GetProcessHandleCount", w.BOOL, c.c_void_p, c.POINTER(w.DWORD))
get_times = api(kernel, "GetProcessTimes", w.BOOL, c.c_void_p, *([c.POINTER(w.FILETIME)]*4))


def cpu_seconds(handle):
    times = [w.FILETIME() for _ in range(4)]
    if not get_times(handle,*(c.byref(t) for t in times)):
        raise c.WinError(c.get_last_error())
    return sum((t.dwHighDateTime << 32) + t.dwLowDateTime for t in times[2:])/1e7


def run(exe, minutes, destination, config=None, fps=30):
    destination.mkdir(parents=True, exist_ok=False)
    if find("PaperEngine.Spanning.Controller", None):
        raise RuntimeError("Existing instance")
    log = destination / "app.log"
    args = [exe, "--fps", str(fps), "--log", log, "--seconds", str(minutes*60+90)]
    if config:
        args.extend(["--config", config])
    app = subprocess.Popen(args)
    handle = open_process(0x0410, False, app.pid)
    try:
        if not handle:
            raise c.WinError(c.get_last_error())
        for _ in range(100):
            if log.exists() and "ready mode=wallpaper" in log.read_text(encoding="utf8"):
                break
            if app.poll() is not None:
                raise RuntimeError("Startup failed")
            time.sleep(.1)
        else:
            raise RuntimeError("Wallpaper unavailable")
        controller = find("PaperEngine.Spanning.Controller", None)
        owner = w.DWORD()
        pid_of(controller, c.byref(owner))
        if owner.value != app.pid:
            raise RuntimeError("Controller ownership mismatch")
        begun = time.monotonic()
        with (destination / "samples.csv").open("w", newline="", encoding="utf8") as stream:
            writer = None
            for index in range(minutes+1):
                remaining = begun + index*60 - time.monotonic()
                if remaining > 0:
                    time.sleep(remaining)
                if app.poll() is not None:
                    raise RuntimeError(f"Premature exit at minute {index}")
                subprocess.run([exe,"--stats"],check=True)
                for _ in range(50):
                    lines = [s for s in log.read_text(encoding="utf8").splitlines() if " sample frames=" in s]
                    if len(lines) == index+1:
                        break
                    time.sleep(.05)
                else:
                    raise RuntimeError("Missing or unexpected statistics sample")
                mem = Memory()
                mem.size = c.sizeof(mem)
                handles = w.DWORD()
                if not get_memory(handle,c.byref(mem),mem.size) or not get_handles(handle,c.byref(handles)):
                    raise c.WinError(c.get_last_error())
                row = dict(minute=index, elapsed_s=round(time.monotonic()-begun,3), pid=app.pid,
                           working_bytes=mem.ws, private_bytes=mem.private, handles=handles.value, cpu_s=cpu_seconds(handle),
                           gdi=gui_count(handle,0), user=gui_count(handle,1),
                           peak_working_bytes=mem.peak_ws, peak_commit_bytes=mem.peak_commit)
                row.update(re.findall(r"(\w+)=([0-9.eE+-]+)",lines[-1]))
                if writer is None:
                    writer = csv.DictWriter(stream, fieldnames=row.keys())
                    writer.writeheader()
                writer.writerow(row)
                stream.flush()
        if time.monotonic()-begun < minutes*60:
            raise RuntimeError("Measurement ended too early")
    finally:
        if handle:
            close_handle(handle)
        if app.poll() is None:
            subprocess.run([exe,"--stop"],check=True)
        if app.wait(timeout=10):
            raise RuntimeError("Unclean shutdown")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--minutes", type=int, default=30)
    parser.add_argument("--config", type=Path)
    parser.add_argument("--fps", type=int, choices=(15,30,60), default=30)
    args = parser.parse_args()
    if args.minutes < 1:
        parser.error("A positive duration is required")
    run(args.exe.resolve(),args.minutes,args.destination.resolve(),args.config,args.fps)
