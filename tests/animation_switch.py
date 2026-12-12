"""Exercise live configuration, paused static scenes, and HWND reuse."""
import ctypes as c
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

from desktop_probe import api, enum_callback, enum_windows, find, name, pid_of, ptr, user, w


def windows(pid):
    result = set()

    @enum_callback
    def visit(hwnd, _):
        found = w.DWORD()
        pid_of(hwnd, c.byref(found))
        if found.value == pid and name(hwnd) == "PaperEngine.Spanning.View":
            result.add(hwnd)
        return True

    enum_windows(visit, 0)
    return result


def run(exe, folder):
    if find("PaperEngine.Spanning.Controller", None):
        raise RuntimeError("Close the existing instance first")
    cfg, clip, log = (folder / name for name in ("settings.json", "clip.json", "app.log"))
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)

    def replace(path, obj):
        draft = folder / "draft.json"
        draft.write_text(json.dumps(obj), encoding="utf-8")
        for _ in range(15):
            try:
                draft.replace(path)
                return
            except PermissionError:
                time.sleep(.03)
        draft.replace(path)

    def config(kind, fps=30, speed=1000):
        animation = {"type": kind}
        if kind == "clip":
            animation.update(file=clip.name, originCell=[-2, 0])
        replace(cfg, {"schemaVersion": 1, "fps": fps, "animation": animation,
                      "playback": {"speedPermille": speed}})

    def clip_content(glyph):
        replace(clip, {"schemaVersion": 1, "width": 3, "height": 2,
                       "frames": [{"durationMs": 80, "rows": [glyph*3, " X "]}]})

    def lines():
        return log.read_text(encoding="utf8").splitlines() if log.exists() else []

    def wait(pattern, start=0):
        deadline = time.monotonic() + 6
        while time.monotonic() < deadline and proc.poll() is None:
            for line in lines()[start:]:
                if re.search(pattern, line):
                    return line
            time.sleep(.025)
        raise RuntimeError(f"Missing {pattern!r}:\n" + "\n".join(lines()[-9:]))

    def send(command):
        pid = w.DWORD()
        pid_of(find("PaperEngine.Spanning.Controller", None), c.byref(pid))
        if pid.value != proc.pid:
            raise RuntimeError("Unexpected controller owner")
        subprocess.run([exe, command], check=True)

    def apply(pattern):
        start = len(lines())
        send("--apply-config")
        return wait(pattern, start)

    clip_content("A")
    config("wave")
    proc = subprocess.Popen([exe, "--preview", "--config", cfg, "--seconds", "40", "--log", log])
    try:
        wait("ready mode=preview")
        original = windows(proc.pid)
        assert original
        send("--pause")
        wait("state=paused")
        config("clip")
        apply(r"config applied .*source=clip .*restarted=1")
        send("--resume")
        wait("state=running")
        start = len(lines())
        send("--stats")
        wait("sample frames=", start)
        time.sleep(.3)
        start = len(lines())
        send("--stats")
        assert "frames=0 presents=0 " in wait("sample frames=", start)
        config("clip", 240, 1250)
        apply(r"config applied .*source=clip .*restarted=0 .*fps=240")
        clip_content("B")
        apply(r"config applied .*source=clip .*restarted=1")
        clip.unlink()
        apply("config rejected ")
        for bad in [0,4.01,"1",None]:
            replace(cfg,{"schemaVersion":1,"animation":{"type":"geometry"},"calibration":{"A":{"scale":bad}}})
            apply("config rejected ")
        replace(cfg,{"schemaVersion":1,"calibration":{"A":{"scale":2,"scaleY":0}}})
        apply("config rejected ")
        config("geometry")
        apply(r"config applied .*source=geometry")
        config("torus")
        apply(r"config applied .*source=torus")
        config("wave")
        start = len(lines())
        send("--apply-config")
        config("torus")
        send("--apply-config")
        wait(r"config applied .*source=torus",start)
        assert windows(proc.pid) == original
        send("--stop")
        assert proc.wait(8) == 0
    finally:
        if proc.poll() is None:
            send("--stop")
            proc.wait(8)


with tempfile.TemporaryDirectory() as directory:
    run(Path(sys.argv[1]).resolve(), Path(directory))
