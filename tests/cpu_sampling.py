"""Observe accounting granularity on an existing PaperEngine controller, without changing its timing."""
import argparse
import csv
import ctypes as c
from ctypes import wintypes as w
import time
from pathlib import Path

from desktop_probe import api, close_handle, find, kernel, open_process, pid_of, ptr


def observe(pid, path, seconds, interval):
    controller = find("PaperEngine.Spanning.Controller", None)
    owner = w.DWORD()
    tid = pid_of(controller, c.byref(owner))
    if not controller or owner.value != pid:
        raise RuntimeError("PID does not own the PaperEngine controller")
    open_thread = api(kernel, "OpenThread", ptr, w.DWORD, w.BOOL, w.DWORD)

    def cycles(fn, handle):
        value = c.c_uint64()
        if not fn(handle, c.byref(value)):
            raise c.WinError(c.get_last_error())
        return value.value

    def times(fn, handle):
        fields = [w.FILETIME() for _ in range(4)]
        if not fn(handle, *(c.byref(f) for f in fields)):
            raise c.WinError(c.get_last_error())
        return [(f.dwHighDateTime << 32) + f.dwLowDateTime for f in fields[2:]]

    proc = open_process(0x1000, False, pid)
    thread = open_thread(0x0800, False, tid)
    try:
        if not proc or not thread:
            raise c.WinError(c.get_last_error())
        pc, tc = [api(kernel, "Query"+kind+"CycleTime", w.BOOL, ptr, c.POINTER(c.c_uint64))
                  for kind in ("Process", "Thread")]
        pt, tt = [api(kernel, "Get"+kind+"Times", w.BOOL, ptr, *([c.POINTER(w.FILETIME)]*4))
                  for kind in ("Process", "Thread")]
        start = time.perf_counter()
        with path.open("x", newline="", encoding="utf8") as stream:
            write = csv.writer(stream)
            write.writerow(["elapsed_s", "pid", "tid", "process_kernel_100ns", "process_user_100ns",
                            "thread_kernel_100ns", "thread_user_100ns", "process_cycles", "thread_cycles"])
            for i in range(round(seconds/interval)+1):
                time.sleep(max(0, start+i*interval-time.perf_counter()))
                write.writerow([time.perf_counter()-start, pid, tid, *times(pt,proc), *times(tt,thread),
                                cycles(pc,proc), cycles(tc,thread)])
    finally:
        if thread:
            close_handle(thread)
        if proc:
            close_handle(proc)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pid", type=int)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--seconds", type=int, default=15)
    parser.add_argument("--interval", type=float, default=.25)
    args = parser.parse_args()
    if args.seconds<=0 or args.interval<=0:
        parser.error("positive duration and interval required")
    observe(args.pid, args.csv, args.seconds, args.interval)
