"""Interactive Release smoke on a local desktop. Uses a session-only config and real HWND pixels."""
import ctypes as c
import math
import json
from pathlib import Path
import subprocess
import sys
import time

from desktop_probe import api, find, ptr, user, view_windows, w
from manager_integration import (command, find_child, get_control, includes, post, raw_pipe,
                                 send, set_text, text, until)
from offset_preview import client_rect
from planet_desktop import read_window
from portable_release import select


def mouse_point(x, y):
    return (round(x) & 65535) | ((round(y) & 65535) << 16)


def moon_offset(days):
    # Independent Horizons TLIST, geocentric ecliptic J2000 to scene axes.
    import csv
    with (Path(__file__).resolve().parents[1] / "fixtures" / "horizons-vectors.csv").open() as stream:
        row = next(r for r in csv.DictReader(stream) if r["target"] == "301" and
                   float(r["jdTDB"]) == 2451545 + days and r["center"] == "399")
    return tuple(float(row[k]) for k in ("x_km", "z_km", "y_km"))


def run(folder, config, out):
    assert not find("PaperEngine.Manager", None) and not find("PaperEngine.Spanning.Controller", None)
    runtime = subprocess.Popen([folder/"PaperEngine.exe", "--config", config, "--log", out/"navigation.log"])
    manager = None
    try:
        until(lambda: find("PaperEngine.Spanning.Controller", None), "runtime startup")
        manager = subprocess.Popen([folder/"PaperEngine.Manager.exe"])
        ui = until(lambda: find("PaperEngine.Manager", None), "Manager startup")
        until(lambda: includes(ui, "Desktop verbunden"), "IPC")
        def read(operation):
            def available():
                try:
                    return raw_pipe(operation)
                except (AssertionError, OSError):
                    return None
            return until(available, operation+" timed out")

        topology = read("GetTopology")["views"]
        initial = read("GetState")
        assert initial["solarExplorerV1"] and initial["sessionOnly"]
        select(ui, "Cosmic Explorer")
        time.sleep(.45)
        preview = until(lambda: find_child(ui, None, "STATIC", "ASCII preview"), "preview")
        rect = w.RECT()
        assert client_rect(preview, c.byref(rect))
        width, height = rect.right, rect.bottom

        def capture(title):
            frame = read_window(preview, width, height)
            assert len(frame.getcolors(100000) or ()) > 6, title+" preview blank"
            frame.save(out/(title+"-manager.png"))
            return frame

        def parameter(index):
            selector = get_control(ui, 129)
            send(selector, 0x14E, index, 0)
            send(ui, 0x111, 129 | (1 << 16), selector)
            return get_control(ui, 130)

        def apply():
            rev = read("GetState")["configRevision"]
            command(ui, 109)
            state = until(lambda: (s := read("GetState"))["configRevision"] > rev and s, "confirmed Apply")
            assert state["wallpaperId"] == "builtin.solar_explorer"
            return state["config"]["animation"]

        def wheel(delta):
            send(preview, 0x20A, (delta & 65535) << 16, 0)

        capture("earth")
        set_text(parameter(5), "0")
        set_text(parameter(6), "1")
        time.sleep(.12)
        set_text(parameter(6), "0")
        time.sleep(.12)
        for _ in range(9):
            wheel(-120)
        time.sleep(1.95)
        log_km = float(text(parameter(1)))
        assert abs(log_km - (4.44269 + 9*.18)) < .0001
        capture("earth-moon")
        assert read("GetState")["configRevision"] == initial["configRevision"]
        mx, my, mz = moon_offset(0)
        pitch = math.radians(18)
        depth = 10**log_km - my*math.sin(pitch) + mz*math.cos(pitch)
        boxes = [v["world"] for v in topology]
        world_w = max(b[2] for b in boxes) - min(b[0] for b in boxes)
        world_h = max(b[3] for b in boxes) - min(b[1] for b in boxes)
        focal_px = world_h * min(width/world_w, height/world_h)/(2*math.tan(math.radians(24)))
        moon_x = width/2 + focal_px*mx/depth
        moon_y = height/2 - focal_px*(my*math.cos(pitch) + mz*math.sin(pitch))/depth
        send(preview, 0x201, 1, mouse_point(moon_x, moon_y))
        send(preview, 0x202, 0, mouse_point(moon_x, moon_y))
        assert send(get_control(ui, 139), 0x147, 0, 0) == 4, "single-click did not select the Moon"
        assert "Mond" in text(get_control(ui, 139)) or includes(ui, "Ausgewählt")
        send(preview, 0x203, 1, mouse_point(moon_x, moon_y))
        time.sleep(.25)
        assert send(get_control(ui, 139), 0x147, 0, 0) == 4, "double-click missed the Moon"
        command(ui, 141)
        time.sleep(.1)
        for _ in range(32):
            wheel(-120)
        time.sleep(1.9)
        assert float(text(parameter(1))) > 10, "continuous wheel zoom did not reach outer planets"
        command(ui, 142)
        time.sleep(3.3)
        capture("system")
        state = apply()
        assert state["focusBody"] == 0 and state["logDistance"] == 10.14
        time.sleep(.5)
        surfaces = sorted(view_windows(runtime.pid))
        assert len(surfaces) == len(topology)
        for i, ((l,t,r,b), hwnd) in enumerate(surfaces):
            read_window(hwnd,r-l,b-t).save(out/f"system-desktop-{i+1}.png")

        send(preview, 0x201, 1, mouse_point(width/2, height/2))
        send(preview, 0x200, 1, mouse_point(width/2+45, height/2+20))
        send(preview, 0x202, 0, mouse_point(width/2+45, height/2+20))
        assert abs(float(text(parameter(2)))) > 4
        send(get_control(ui, 139), 0x14E, 7, 0)
        command(ui, 140)
        time.sleep(3.4)
        capture("saturn")
        state = apply()
        assert state["focusBody"] == 7 and state["yaw"] != 0
        command(ui, 141)
        time.sleep(3.4)
        # Resume the default orbital clock before transferring the Earth view.
        set_text(parameter(5), ".0045")
        time.sleep(.15)
        assert apply()["focusBody"] == 3
        time.sleep(3.4)
        for i, ((l,t,r,b), hwnd) in enumerate(surfaces):
            read_window(hwnd,r-l,b-t).save(out/f"earth-desktop-{i+1}.png")
        assert read("GetTopology")["views"] == topology
        observations = []
        for v in topology:
            l,t,r,b = v["desktop"]
            observations.append(dict(resolution=[r-l,b-t], dpi=v["dpi"], world=v["world"]))
        (out/"navigation.json").write_text(json.dumps(dict(outputs=observations,
            selectedMoonByDoubleClick=True, previewEditsLocal=True, appliedSaturn=True, returnedToEarth=True),
            indent=2), encoding="utf8")
        print(f"Wheel Earth to Moon to outer planets, double-click Moon, drag, overview, Saturn, Earth and Apply passed on {len(surfaces)} outputs.")
    finally:
        if runtime.poll() is None:
            subprocess.run([folder/"PaperEngine.exe", "--stop"], check=True, timeout=6)
            runtime.wait(6)
        if manager and manager.poll() is None:
            if ui := find("PaperEngine.Manager", None):
                post(ui, 0x10, 0, 0)
            manager.wait(6)


if __name__ == "__main__":
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    folder, config, out = (Path(x).resolve() for x in sys.argv[1:])
    out.mkdir(parents=True, exist_ok=True)
    run(folder, config, out)
