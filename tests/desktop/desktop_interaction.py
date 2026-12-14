"""Native v0.8.1 desktop smoke. Run only on a test desktop with PaperEngine stopped."""
import argparse
import ctypes as c
from ctypes import wintypes as w
import csv
from itertools import product
import json
import math
from pathlib import Path
import subprocess
import time

from desktop_probe import ancestor, api, at, create, destroy, find, gdi, get_dc, name, pid_of, ptr, release_dc, user, view_windows
from manager_integration import get_control, includes, post, raw_pipe, send, until
from portable_release import state

ROOT = Path(__file__).resolve().parents[2]
get_fg = api(user, "GetForegroundWindow", ptr)
shell = api(user, "GetShellWindow", ptr)
foreground = api(user, "SetForegroundWindow", w.BOOL, ptr)
key = api(user, "keybd_event", None, c.c_ubyte, c.c_ubyte, w.DWORD, c.c_size_t)
mouse = api(user, "mouse_event", None, w.DWORD, w.DWORD, w.DWORD, w.DWORD, c.c_size_t)
cursor_to = api(user, "SetCursorPos", w.BOOL, c.c_int, c.c_int)
cursor_get = api(user, "GetCursorPos", w.BOOL, c.POINTER(w.POINT))
style = api(user, "GetWindowLongPtrW", c.c_ssize_t, ptr, c.c_int)
pixel = api(gdi, "GetPixel", w.DWORD, ptr, c.c_int, c.c_int)


def keys(*pressed):
    for code in pressed:
        key(code, 0, 0, 0)
    for code in reversed(pressed):
        key(code, 0, 2, 0)


def hotkey():
    keys(0x11, 0x12, 0x20)


def process(hwnd):
    result = w.DWORD()
    pid_of(hwnd, c.byref(result))
    return result.value


def visible_root(point):
    return ancestor(at(w.POINT(*point)), 2)


def scene_pixels(centre):
    dc = get_dc(None)
    if not dc:
        raise c.WinError(c.get_last_error())
    try:
        return [pixel(dc, centre[0] + dx, centre[1] + dy)
                for dx in range(-48, 49, 4) for dy in range(-48, 49, 4)]
    finally:
        release_dc(None, dc)

def astro_positions():
    """Independent J2000 TDB vector fixture, converted to PaperEngine scene axes."""
    ids = {199: 1, 299: 2, 399: 3, 301: 4, 499: 5, 599: 6, 699: 7, 799: 8, 899: 9}
    result = {0: (0, 0, 0)}
    with (ROOT / "tests/fixtures/horizons-vectors.csv").open() as source:
        for row in csv.DictReader(source):
            target = int(row["target"])
            if target in ids and float(row["jdTDB"]) == 2451545:
                result[ids[target]] = tuple(float(row[k]) for k in ("x_km", "z_km", "y_km"))
    result[4] = tuple(a + b for a, b in zip(result[3], result[4]))
    return result


def scene_bounds(views):
    return (min(v["world"][0] for v in views), min(v["world"][1] for v in views),
            max(v["world"][2] for v in views), max(v["world"][3] for v in views))


def native(view, x, y):
    l, t, r, b = view["desktop"]
    wx, wy, wr, wb = view["world"]
    return round(l + (x - wx) * (r - l) / (wr - wx)), round(t + (y - wy) * (b - t) / (wb - wy))


def centre_of_body(views, animation, body):
    positions = astro_positions()
    lo, top, hi, bottom = scene_bounds(views)
    yaw, pitch = (math.radians(animation.get(k, 0)) for k in ("yaw", "pitch"))
    out = (math.cos(pitch) * math.sin(yaw), math.sin(pitch), -math.cos(pitch) * math.cos(yaw))
    right = (math.cos(yaw), 0, math.sin(yaw))
    up = (-math.sin(yaw) * math.sin(pitch), math.cos(pitch), math.cos(yaw) * math.sin(pitch))
    offset = tuple(a - b for a, b in zip(positions[body], positions[animation["focusBody"]]))
    focal = (bottom - top) / (2 * math.tan(math.radians(24)))
    depth = 10 ** animation["logDistance"] - math.fsum(a * b for a, b in zip(out, offset))
    if depth <= 1:
        return None
    x = (lo + hi) / 2 + focal * math.fsum(a * b for a, b in zip(right, offset)) / depth
    y = (top + bottom) / 2 - focal * math.fsum(a * b for a, b in zip(up, offset)) / depth
    return next((native(v, x, y) for v in views
                 if v["world"][0] < x < v["world"][2] and v["world"][1] < y < v["world"][3]), None)


def run(folder, out, restart_explorer):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    assert not find("PaperEngine.Manager", None) and not find("PaperEngine.Spanning.Controller", None)
    out.mkdir(parents=True, exist_ok=True)
    config = json.loads((ROOT / "examples/calibration-27g2g8-wave.json").read_bytes())
    animation = dict(type="solar_explorer", generatorVersion=1, epochDay=0, daysPerSecond=0,
                     orbitLines=False, bodyLabels=False, focusBody=3,
                     logDistance=math.log10(1.65 * 6371), yaw=0, pitch=18)
    config.update(schemaVersion=2, animation=animation)
    config_path = out / "session.json"
    config_path.write_text(json.dumps(config), encoding="utf-8")
    exe = folder / "PaperEngine.exe"
    initial_focus = get_fg()
    initial_cursor = w.POINT()
    cursor_get(c.byref(initial_cursor))
    runtime = subprocess.Popen([exe, "--config", config_path, "--log", out / "runtime.log"])
    manager = None
    result = {}
    try:
        until(lambda: state().get("mode") == "wallpaper" and state().get("sessionOnly"), "isolated wallpaper")
        assert state()["desktopHotkeyRegistered"], "Ctrl+Alt+Space was unavailable"
        views = sorted(raw_pipe("GetTopology")["views"], key=lambda v: v["desktop"][0])
        assert len(views) == 3 and views[0]["desktop"][0] < 0 and views[2]["dpi"] == 144
        assert len(view_windows(runtime.pid)) == 3

        def enter():
            foreground(shell())
            time.sleep(.2)
            if name(get_fg()) not in ("Progman", "WorkerW"):
                # SetForegroundWindow can be refused for a background test runner.
                # A single click on Explorer's own desktop is an explicit focus action.
                candidates = [(l + (r-l)*3//4, t + (b-t)*2//3) for l, t, r, b in
                              (v["desktop"] for v in views)]
                point = next((p for p in candidates if name(visible_root(p)) in ("Progman", "WorkerW")), None)
                assert point, "no exposed shell point from which to activate the input layer"
                cursor_to(*point)
                mouse(2, 0, 0, 0, 0)
                mouse(4, 0, 0, 0, 0)
                until(lambda: name(get_fg()) in ("Progman", "WorkerW"), "Explorer desktop focus")
            hotkey()
            until(lambda: state().get("desktopInteraction"), "native global hotkey did not acquire the desktop")
            hwnd = until(lambda: find("PaperEngine.Desktop.Input", None), "input window missing")
            assert get_fg() == hwnd and not style(hwnd, -20) & 8, "overlay is topmost or not foreground"
            until(lambda: find("PaperEngine.Desktop.Badge", None), "mode indicator")
            time.sleep(.2)
            return hwnd

        def leave():
            until(lambda: not find("PaperEngine.Desktop.Input", None) and
                  not find("PaperEngine.Desktop.Badge", None) and not state().get("desktopInteraction"),
                  "input windows survived exit")

        lo, top, hi, bottom = scene_bounds(views)
        x, y = (lo + hi) / 2, (top + bottom) / 2
        screen_centre = native(views[1], x, y)
        time.sleep(.25)
        desktop_visible = name(visible_root(screen_centre)) in ("Progman", "WorkerW")
        before = scene_pixels(screen_centre) if desktop_visible else None
        hwnd = enter()
        result["inputWithoutManager"] = not find("PaperEngine.Manager", None)
        result["style"] = hex(style(hwnd, -20))
        if before and len(set(before)) > 2:
            after = scene_pixels(screen_centre)
            assert len(set(after)) > 2, "input layer hid wallpaper pixels"
            result["samplesUnchangedUnderOverlay"] = sum(a == b for a, b in zip(before, after))
            result["sampledPixels"] = len(before)
        # The close Earth crosses both illuminated boundaries in this specific geometry.
        test_points = [native(v, v["world"][2] - 8 if index < 2 else v["world"][0] + 8, y)
                       for index, v in enumerate(views)]
        result["pickedEarthAtDpi"] = []
        for point, view in zip(test_points, views):
            if visible_root(point) != hwnd:
                continue  # Covered monitor is intentionally not an input target.
            seq = state()["stateSeq"]
            assert cursor_to(*point)
            mouse(2, 0, 0, 0, 0)
            mouse(4, 0, 0, 0, 0)
            until(lambda: (v := state()).get("selectedBody") == 3 and v.get("stateSeq", 0) > seq,
                  f"Earth not picked at {point}")
            result["pickedEarthAtDpi"].append(view["dpi"])
            time.sleep(.56)  # Keep the single clicks separate.
        assert result["pickedEarthAtDpi"], "no visible physical output could pick Earth"

        # A quick second press followed by movement is a drag, even when Windows
        # initially reports it as a double-click on the already selected planet.
        drag_candidates = [(screen_centre[0] - 25, screen_centre[1]), test_points[2],
                           (test_points[0][0] - 30, test_points[0][1])]
        drag_start = next((p for p in drag_candidates
                           if visible_root(p) == hwnd and visible_root((p[0] + 20, p[1])) == hwnd), None)
        if drag_start:
            drag_end = (drag_start[0] + 20, drag_start[1])
            rev = state()["configRevision"]
            cursor_to(*drag_start)
            mouse(2, 0, 0, 0, 0)
            mouse(4, 0, 0, 0, 0)
            time.sleep(.06)
            mouse(2, 0, 0, 0, 0)
            time.sleep(.04)
            cursor_to(*drag_end)
            time.sleep(.04)
            mouse(4, 0, 0, 0, 0)
            changed = until(lambda: (v := state()).get("configRevision", 0) > rev and v, "second press drag")
            gesture = changed["config"]["animation"]
            assert gesture["logDistance"] == animation["logDistance"], "second press started a focus flight"
            assert abs(gesture["yaw"] + 6.4) < .02
            result["doublePressDrag"] = True

        left, right = test_points[1:]
        if all(visible_root(point) == hwnd for point in (left, right)):
            yaw = state()["config"]["animation"]["yaw"]
            rev = state()["configRevision"]
            cursor_to(1912, left[1])
            assert visible_root((1912, left[1])) == hwnd
            mouse(2, 0, 0, 0, 0)
            time.sleep(.04)
            cursor_to(1932, left[1])
            time.sleep(.04)
            mouse(4, 0, 0, 0, 0)
            changed = until(lambda: (v := state()).get("configRevision", 0) > rev and v, "cross-monitor drag")
            assert abs(changed["config"]["animation"]["yaw"] - yaw + 6.4) < .02
            result["crossMonitorDrag"] = True

        rev = state()["configRevision"]
        cursor_to(*(right if visible_root(right) == hwnd else left))
        mouse(0x800, 0, 0, -120 & 0xFFFFFFFF, 0)
        changed = until(lambda: (v := state()).get("configRevision", 0) > rev and v, "native wheel")
        assert abs(changed["config"]["animation"]["logDistance"] - animation["logDistance"] - .09) < 1e-6
        keys(0x1B)
        leave()
        result["escAndRelease"] = all(visible_root(p) != hwnd for p in test_points)

        hwnd = enter()
        hotkey()
        leave()
        result["secondHotkey"] = True

        hwnd = enter()
        foreign = create(0, "STATIC", "PaperEngine test application", 0x10CF0000, 100, 100, 360, 240,
                         None, None, None, None)
        assert foreign
        try:
            foreground(foreign)
            until(lambda: get_fg() == foreign, "test application's foreground")
            leave()
            hotkey()
            time.sleep(.15)
            assert get_fg() == foreign and not find("PaperEngine.Desktop.Input", None)
            result["foreignFocus"] = True
        finally:
            destroy(foreign)

        sun_minimum = math.log10(1.65 * 695700.)
        animation.update(focusBody=0, logDistance=sun_minimum, yaw=0, pitch=18)
        config_path.write_text(json.dumps(config), encoding="utf-8")
        subprocess.run([exe, "--apply-config"], check=True, timeout=6)
        until(lambda: state()["config"]["animation"]["focusBody"] == 0, "Sun close-up")
        time.sleep(3.2)
        hwnd = enter()
        if drag_start and all(visible_root(point) == hwnd for point in (drag_start, drag_end)):
            cursor_to(*drag_start)
            mouse(0x800, 0, 0, 120, 0)
            time.sleep(.15)
            assert abs(state()["config"]["animation"]["logDistance"] - sun_minimum) < 1e-6
            mouse(2, 0, 0, 0, 0)
            time.sleep(.04)
            cursor_to(*drag_end)
            time.sleep(.04)
            mouse(4, 0, 0, 0, 0)
            until(lambda: abs(state()["config"]["animation"]["yaw"] + 6.4) < .02, "Sun close-up drag")
            mouse(0x800, 0, 0, -120 & 0xFFFFFFFF, 0)
            until(lambda: abs(state()["config"]["animation"]["logDistance"] - sun_minimum - .09) < 1e-6,
                  "fine Sun zoom")
            result["sunCloseDragAndZoom"] = True
        keys(0x1B)
        leave()

        # A visible non-focus target, chosen from astronomy and geometry alone.
        for source, target, distance, angles in [(7, 6, 10.14, (0, 35, -35, 90, -90)),
                                                 (0, 1, 8.7, (0, 35, -35, 90, -90))]:
            for zoom, yaw, pitch in product((distance, distance-.5, distance-1), angles, (40, 20, 0, -20)):
                animation.update(focusBody=source, logDistance=zoom, yaw=yaw, pitch=pitch)
                point = centre_of_body(views, animation, target)
                if point and name(visible_root(point)) in ("Progman", "WorkerW"):
                    break
            else:
                raise AssertionError(f"no unoccluded desktop location for body {target}")
            config_path.write_text(json.dumps(config), encoding="utf-8")
            rev = state()["configRevision"]
            subprocess.run([exe, "--apply-config"], check=True, timeout=6)
            until(lambda: state().get("configRevision", 0) > rev and
                  state()["config"]["animation"]["focusBody"] == source, "prepared camera pose")
            time.sleep(3.2)
            hwnd = enter()
            assert visible_root(point) == hwnd
            cursor_to(*point)
            for _ in range(2):
                mouse(2, 0, 0, 0, 0)
                mouse(4, 0, 0, 0, 0)
                time.sleep(.05)
            until(lambda: state()["config"]["animation"]["focusBody"] == target, f"double-click to body {target}")
            keys(0x1B)  # Interrupt input while a focus flight is still active.
            leave()
        result["focusFlights"] = ["Saturn → Jupiter", "Sonne → Merkur"]

        manager = subprocess.Popen([folder / "PaperEngine.Manager.exe"])
        ui = until(lambda: find("PaperEngine.Manager", None), "Manager restart")
        until(lambda: includes(ui, "Desktop verbunden"), "Manager did not reconnect")
        until(lambda: send(get_control(ui, 139), 0x147, 0, 0) == 1, "Manager did not read the desktop target")
        assert post(ui, 0x10, 0, 0)
        manager.wait(6)
        result["managerCameraRestored"] = True

        if restart_explorer:
            hwnd = enter()
            explorer = process(shell())
            before = state()["topologyVersion"]
            subprocess.run(["taskkill.exe", "/PID", str(explorer), "/F"], check=True, timeout=10,
                           stdout=subprocess.DEVNULL)
            time.sleep(1.)
            if not shell():
                subprocess.Popen(["explorer.exe"])
            until(lambda: shell() and process(shell()) != explorer, "Explorer did not restart", seconds=15)
            until(lambda: state().get("topologyVersion", 0) > before and len(view_windows(runtime.pid)) == 3,
                  "wallpaper did not reattach after Explorer", seconds=20)
            leave()
            assert raw_pipe("GetTopology")["views"] == views or sorted(
                raw_pipe("GetTopology")["views"], key=lambda v: v["desktop"][0]) == views
            hwnd = enter()
            result["explorerRecovered"] = True
        else:
            hwnd = enter()
        subprocess.run([exe, "--stop"], check=True, timeout=6)
        assert runtime.wait(6) == 0
        assert not find("PaperEngine.Desktop.Input", None) and not find("PaperEngine.Desktop.Badge", None)
        result["shutdownRemovedWindows"] = True
        (out / "results.json").write_text(json.dumps(result, indent=2, ensure_ascii=False), encoding="utf-8")
        print(json.dumps(result, ensure_ascii=True))
    finally:
        if runtime.poll() is None:
            subprocess.run([exe, "--stop"], timeout=6)
            runtime.wait(6)
        if manager and manager.poll() is None:
            ui = find("PaperEngine.Manager", None)
            if ui:
                post(ui, 0x10, 0, 0)
            manager.wait(6)
        cursor_to(initial_cursor.x, initial_cursor.y)
        if initial_focus:
            foreground(initial_focus)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("folder", type=Path)
    cli.add_argument("out", type=Path)
    cli.add_argument("--restart-explorer", action="store_true")
    args = cli.parse_args()
    run(args.folder.resolve(), args.out.resolve(), args.restart_explorer)

