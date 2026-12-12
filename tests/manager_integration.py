"""Exercise actual HWND pixels, confirmed IPC and process ownership on Windows."""
import ctypes as c
from ctypes import wintypes as w
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time

from desktop_probe import api, enum_callback, enum_children, find, kernel, post, user
from offset_preview import capture, client_rect

PTR = c.c_void_p
send = api(user, "SendMessageW", c.c_ssize_t, PTR, w.UINT, w.WPARAM, w.LPARAM)
get_control = api(user, "GetDlgItem", PTR, PTR, c.c_int)
find_child = api(user, "FindWindowExW", PTR, PTR, PTR, w.LPCWSTR, w.LPCWSTR)
show = api(user, "ShowWindow", w.BOOL, PTR, c.c_int)
create_file = api(kernel, "CreateFileW", PTR, w.LPCWSTR, w.DWORD, w.DWORD, PTR, w.DWORD, w.DWORD, PTR)
read_file = api(kernel, "ReadFile", w.BOOL, PTR, PTR, w.DWORD, c.POINTER(w.DWORD), PTR)
write_file = api(kernel, "WriteFile", w.BOOL, PTR, PTR, w.DWORD, c.POINTER(w.DWORD), PTR)
close = api(kernel, "CloseHandle", w.BOOL, PTR)


def until(test, description, seconds=6):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        result = test()
        if result:
            return result
        time.sleep(.04)
    raise AssertionError(description)


def text(window):
    chars = c.create_unicode_buffer(2048)
    send(window, 0xD, len(chars), c.addressof(chars))
    return chars.value


def labels(window):
    result = []

    @enum_callback
    def collect(child, _):
        result.append(text(child))
        return True

    enum_children(window, collect, 0)
    return result


def includes(window, expected):
    return any(expected in value for value in labels(window))


def set_text(window, value):
    buffer = c.create_unicode_buffer(value)
    assert send(window, 0xC, 0, c.addressof(buffer))


def command(window, identifier):
    # Standard BN_CLICKED notification. No keyboard injection into other applications.
    assert post(window, 0x111, identifier, 0)


def image(window):
    hwnd = find_child(window, None, "STATIC", "ASCII preview")
    if not hwnd:
        return None
    rect = w.RECT()
    if not client_rect(hwnd, c.byref(rect)) or min(rect.right, rect.bottom) <= 0:
        return None
    pixels = capture(hwnd, rect.right, rect.bottom)[1]
    return hash(pixels) if max(pixels[1::4]) > 90 else None


def raw_pipe(operation):
    # The test process deliberately has no write authority over the desktop state.
    pipe_root = Path(r"\\.\pipe")
    for name in os.listdir(pipe_root):
        if not name.startswith("PaperEngine.v1."):
            continue
        endpoint = pipe_root / name
        handle = create_file(str(endpoint), 0x100183, 0, None, 3, 0x110000, None)
        if handle != PTR(-1).value:
            break
    else:
        raise AssertionError("no free PaperEngine endpoint")
    try:
        b = json.dumps(dict(v=1, type=operation, requestId=operation, paused=True)).encode()
        frame = c.create_string_buffer(struct.pack("<I", len(b)) + b)
        transferred = w.DWORD()
        assert write_file(handle, frame, len(b) + 4, c.byref(transferred), None)
        answer = c.create_string_buffer(65540)
        assert read_file(handle, answer, len(answer), c.byref(transferred), None)
        assert struct.unpack_from("<I", answer.raw)[0] == transferred.value - 4
        return json.loads(answer.raw[4:transferred.value])
    finally:
        close(handle)


def run(exe, manager, config, folder):
    assert not find("PaperEngine.Spanning.Controller", None)
    assert not find("PaperEngine.Manager", None)
    log = folder / "runtime.log"
    processes = []

    def start():
        proc = subprocess.Popen([exe, "--config", config, "--log", log])
        processes.append(proc)
        until(lambda: log.is_file() and "ready mode=wallpaper" in log.read_text(encoding="utf8"),
              "no wallpaper window behind Explorer icons")
        return proc

    def cli(flag):
        subprocess.run([exe, flag], check=True, timeout=6)

    try:
        ui = subprocess.Popen([manager])
        processes.append(ui)
        root = until(lambda: find("PaperEngine.Manager", None), "Manager never opened")
        wave = until(lambda: image(root), "wave pixels missing while runtime offline")
        until(lambda: (next_frame := image(root)) and next_frame != wave, "wave was static")
        assert not find("PaperEngine.Spanning.Controller", None)
        desktop = start()
        until(lambda: includes(root, "Desktop verbunden"), "Manager did not connect to a later runtime")
        assert subprocess.run([manager], timeout=5).returncode == 0 and ui.poll() is None
        assert raw_pipe("SetPaused").get("code") == "Denied"
        assert raw_pipe("GetState")["manualPaused"] is False
        controller = find("PaperEngine.Spanning.Controller", None)
        assert post(controller, 0x800A, 1, 0)
        assert raw_pipe("GetState")["manualPaused"] is False

        # Draft remains local and is fenced by the revision active when editing began.
        speed = get_control(root, 111)
        fps = get_control(root, 113)
        edit_fps = find_child(fps, None, "Edit", None)
        assert edit_fps
        send(edit_fps, 0xB1, 0, -1)  # EM_SETSEL selects the current rate.
        for digit in "237":
            send(edit_fps, 0x102, ord(digit), 1)  # WM_CHAR exercises CBN_EDITCHANGE.
        assert text(fps) == "237" and raw_pipe("GetState")["fps"] != 237
        assert raw_pipe("GetState")["configRevision"] == 0
        cli("--apply-config")
        until(lambda: raw_pipe("GetState")["configRevision"] == 1, "CLI reload did not commit")
        command(root, 109)
        until(lambda: includes(root, "Zwischenzeitlich geändert"), "stale draft was not rejected")
        command(root, 110)
        until(lambda: includes(root, "Entwurf zurückgesetzt"), "reset did not complete before editing")
        set_text(speed, "1250")
        set_text(fps, "237")
        assert text(fps) == "237" and raw_pipe("GetState")["fps"] != 237
        command(root, 109)
        until(lambda: includes(root, "Aktiv · Welle"), "Manager did not receive terminal Applied")
        status = raw_pipe("GetState")
        assert status["config"]["playback"]["speedPermille"] == 1250 and status["configRevision"] == 2
        assert status["fps"] == 237 and status["config"]["fps"] == 237, "typed FPS did not reach the runtime"
        # The first descriptor row is the Welle amplitude. The editor uses the same
        # field for every numeric parameter and must leave the desktop untouched until Apply.
        amplitude = get_control(root, 130)
        assert amplitude and float(text(amplitude)) == 1
        set_text(amplitude, "1,5")
        until(lambda: text(amplitude) == "1,5", "parameter edit did not arrive")
        assert raw_pipe("GetState")["configRevision"] == 2
        command(root, 109)
        changed = until(lambda: (state := raw_pipe("GetState"))["configRevision"] == 3 and state,
                        "parameter editor did not apply")
        assert changed["config"]["animation"]["amplitudeScale"] == 1.5

        command(root, 107)
        topology = raw_pipe("GetTopology")["views"]
        assert topology and all(len(view["world"]) == 4 for view in topology)
        until(lambda: includes(root, "%"), "monitor scaling missing from UI")
        command(root, 106)
        for title in ("Torus", "Segel"):
            list_window = get_control(root, 101)
            expected = "Dreidimensionaler" if title == "Torus" else "Mitgelieferter"
            previous = image(root)
            post(list_window, 0x100, 0x24, 0)  # Home, then Down through the visible rows
            time.sleep(.08)
            for _ in range(send(list_window, 0x1004, 0, 0)):
                if includes(root, expected):
                    break
                post(list_window, 0x100, 0x28, 0)
                time.sleep(.08)
            assert includes(root, expected), f"could not select {title}"
            until(lambda: (frame := image(root)) and frame != previous, f"preview pixels missing for {title}")

        assert raw_pipe("GetState")["planetV1"] is True
        for title, distance in (("Blaue Stunde", 4.35), ("Nachtpassage", 4.25)):
            listing = get_control(root, 101)
            previous = image(root)
            post(listing, 0x100, 0x24, 0)
            for _ in range(send(listing, 0x1004, 0, 0)):
                time.sleep(.08)
                if includes(root, title):
                    break
                post(listing, 0x100, 0x28, 0)
            assert includes(root, title), f"could not select {title}"
            until(lambda: (frame := image(root)) and frame != previous, f"preview pixels missing for {title}")
            selector = get_control(root, 129)
            send(selector, 0x14E, 1, 0)
            send(root, 0x111, 129 | (1 << 16), selector)
            until(lambda: text(get_control(root,130)) in (str(distance), str(distance).replace(".",",")),
                  "preset distance is missing")
            revision = raw_pipe("GetState")["configRevision"]
            set_text(get_control(root,130), "4,1")
            assert raw_pipe("GetState")["configRevision"] == revision
            command(root, 109)
            changed = until(lambda: (state := raw_pipe("GetState"))["configRevision"] > revision and state,
                            "planet preset did not commit")
            assert changed["wallpaperId"] == "builtin.planet" and title in changed["name"]
            assert changed["config"]["animation"]["cameraDistance"] == 4.1
            until(lambda: includes(root, "Aktiv · Planet"), "manager did not confirm the planet")

        show(root, 6)
        time.sleep(.15)
        show(root, 9)
        until(lambda: image(root), "preview did not restore after minimizing")
        assert post(root, 0x10, 0, 0)
        assert ui.wait(6) == 0 and desktop.poll() is None

        ui = subprocess.Popen([manager])
        processes.append(ui)
        root = until(lambda: find("PaperEngine.Manager", None), "second opening failed")
        until(lambda: includes(root, "Desktop verbunden"), "second opening could not subscribe")
        first_instance = raw_pipe("GetState")["instanceId"]
        desktop.terminate()  # controlled crash of this test's runtime, not Explorer
        desktop.wait(6)
        until(lambda: includes(root, "Runtime offline"), "Manager did not detect runtime loss")
        log.unlink()
        desktop = start()
        until(lambda: includes(root, "Desktop verbunden"), "Manager did not reconnect")
        assert raw_pipe("GetState")["instanceId"] != first_instance
        cli("--stop")
        assert desktop.wait(6) == 0 and ui.wait(6) == 0
        print("Shared preview pixels, singleton, sequencing, authorization, restart and shutdown passed.")
    finally:
        for proc in reversed(processes):
            if proc.poll() is not None:
                continue
            if Path(proc.args[0]) == exe:
                subprocess.run([exe, "--stop"], timeout=6)
            elif root := find("PaperEngine.Manager", None):
                post(root, 0x10, 0, 0)
            try:
                proc.wait(2)
            except subprocess.TimeoutExpired:
                proc.terminate()
                proc.wait(5)


if __name__ == "__main__":
    args = [Path(arg).resolve() for arg in sys.argv[1:]]
    with tempfile.TemporaryDirectory(dir=args[0].parent) as temporary:
        run(*args, Path(temporary))
