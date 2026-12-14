"""Read the fixture's GUI totals and the input contexts belonging to its threads."""
import ctypes as c
from ctypes import wintypes as w
from dataclasses import dataclass

from desktop_probe import api, close_handle, gui_resources, kernel, ptr


class ThreadEntry(c.Structure):
    _fields_ = [
        ("size", w.DWORD), ("usage", w.DWORD), ("tid", w.DWORD), ("pid", w.DWORD),
        ("basePriority", w.LONG), ("priorityDelta", w.LONG), ("flags", w.DWORD),
    ]


thread_snapshot = api(kernel, "CreateToolhelp32Snapshot", ptr, w.DWORD, w.DWORD)
first_thread = api(kernel, "Thread32First", w.BOOL, ptr, c.POINTER(ThreadEntry))
next_thread = api(kernel, "Thread32Next", w.BOOL, ptr, c.POINTER(ThreadEntry))
imc_callback = c.WINFUNCTYPE(w.BOOL, ptr, w.LPARAM)
enum_imc = api(c.WinDLL("imm32", use_last_error=True), "ImmEnumInputContext",
               w.BOOL, w.DWORD, imc_callback, w.LPARAM)


def thread_contexts(pid):
    snapshot = thread_snapshot(4, 0)  # TH32CS_SNAPTHREAD
    if snapshot == ptr(-1).value:
        raise c.WinError(c.get_last_error())
    try:
        contexts = {}
        entry = ThreadEntry()
        entry.size = c.sizeof(entry)
        if not first_thread(snapshot, c.byref(entry)):
            raise c.WinError(c.get_last_error())
        while True:
            if entry.pid == pid:
                handles = set()

                @imc_callback
                def collect(handle, _):
                    handles.add(handle)
                    return True

                c.set_last_error(0)
                if not enum_imc(entry.tid, collect, 0) and c.get_last_error():
                    raise c.WinError(c.get_last_error())
                contexts[entry.tid] = frozenset(handles)
            if not next_thread(snapshot, c.byref(entry)):
                if c.get_last_error() != 18:  # ERROR_NO_MORE_FILES
                    raise c.WinError(c.get_last_error())
                return contexts
    finally:
        close_handle(snapshot)


@dataclass
class Resources:
    gdi: int
    user: int
    contexts: dict

    def counts(self):
        return self.gdi, self.user


def sample_resources(pid):
    # The driver may still be starting a worker while we enumerate the threads.
    for _ in range(3):
        before = gui_resources(pid)
        try:
            contexts = thread_contexts(pid)
        except OSError as error:
            # A thread in the Toolhelp snapshot can exit before the IMM query.
            if error.winerror not in (87, 1444):  # INVALID_PARAMETER, INVALID_THREAD_ID
                raise
            continue
        if gui_resources(pid) == before:
            return Resources(*before, contexts)
    raise RuntimeError("No stable thread and GUI resource snapshot after three attempts")


def check_first_recovery(before, after):
    if before.counts() == after.counts():
        return
    # Only a single initial HIMC on each newly observed thread can explain warm-up.
    # Retain the exact counter check for all other objects and all existing contexts.
    added = {tid: handles for tid, handles in after.contexts.items() if tid not in before.contexts and handles}
    preserved = all(after.contexts.get(tid, frozenset()) == handles for tid, handles in before.contexts.items())
    if (before.gdi != after.gdi or not preserved or not added or
            not all(len(handles) == 1 for handles in added.values()) or
            after.user - before.user != len(added)):
        raise RuntimeError(f"Unexplained GUI change {before.counts()} -> {after.counts()}, new contexts {added}")
    print(f"First recovery {before.counts()} -> {after.counts()}, new thread HIMCs {added}")
