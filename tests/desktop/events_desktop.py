"""Short Windows acceptance of the tray and eclipse events in an isolated PaperEngine session."""
import ctypes as c
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import subprocess
import sys
import time
import uuid

from PIL import ImageChops, ImageGrab

from cover_windows import MonitorInfo
from desktop_interaction import cursor_get, cursor_to, keys, mouse, process
from desktop_probe import api, find, ptr, user, view_windows, w, window_rect
from manager_integration import command, find_child, get_control, image, includes, post, send, set_text, text, until
from offset_preview import client_rect
from planet_desktop import read_window
from planetary_visuals_desktop import capture_preview, save_desktop
from portable_release import state


class NotifyIcon(c.Structure):
    _fields_ = [("size", w.DWORD), ("window", ptr), ("id", w.UINT), ("guid", c.c_ubyte * 16)]


def tray_earth(pid, out):
    controller = find("PaperEngine.Spanning.Controller", None)
    assert controller and process(controller) == pid
    bounds = w.RECT()
    get_rect = api(c.windll.shell32, "Shell_NotifyIconGetRect", c.c_long, c.POINTER(NotifyIcon), c.POINTER(w.RECT))
    icon = NotifyIcon(c.sizeof(NotifyIcon), controller, 1, (c.c_ubyte * 16).from_buffer_copy(
        uuid.UUID("682da6c9-1c31-4c0f-ba84-f114453497a1").bytes_le))
    tray = find("Shell_TrayWnd", None)
    restore = w.POINT()
    cursor_get(c.byref(restore))
    if tray:
        # Reveal an auto-hidden taskbar without changing its settings.
        near = api(user, "MonitorFromWindow", ptr, ptr, w.DWORD)
        info = api(user, "GetMonitorInfoW", w.BOOL, ptr, c.POINTER(MonitorInfo))
        monitor = MonitorInfo()
        monitor.size = c.sizeof(monitor)
        if info(near(tray, 2), c.byref(monitor)):
            cursor_to(monitor.monitor.right - 85, monitor.monitor.bottom - 1)
            time.sleep(.45)
    result = get_rect(c.byref(icon), c.byref(bounds))
    window_from_point = api(user, "WindowFromPoint", ptr, w.POINT)
    point = w.POINT((bounds.left + bounds.right) // 2, (bounds.top + bounds.bottom) // 2)
    position = result == 0 and bounds.right > bounds.left and bounds.bottom > bounds.top
    hit = window_from_point(point) if position else None
    if not hit and tray:
        overflow = subprocess.run(["powershell", "-NoProfile", "-File", Path(__file__).with_name("events_tray.ps1")],
                                  text=True, capture_output=True, timeout=7)
        coordinates = overflow.stdout.strip().split()
        if overflow.returncode == 0 and len(coordinates) == 2:
            point = w.POINT(*map(int, coordinates))
            hit = window_from_point(point)
    opened = "Shell callback"
    if hit and tray and process(hit) == process(tray):
        cursor_to(point.x, point.y)
        mouse(0x0008, 0, 0, 0, 0)
        mouse(0x0010, 0, 0, 0, 0)
        try:
            until(lambda: (win := find("#32768", None)) and process(win) == pid, "Tray context menu", 1.5)
        except AssertionError:
            if (popup := find("#32768", None)) and process(popup) == process(tray):
                keys(0x1B)
        else:
            opened = "taskbar icon"
    if opened == "Shell callback":
        assert post(controller, 0x8000 + 12, 0, 0x007B)  # Existing NIM context-menu callback.
    popup = until(lambda: (win := find("#32768", None)) and process(win) == pid and win, "PaperEngine tray menu")
    try:
        time.sleep(.25)  # Wait for the native menu's compositor animation.
        assert window_rect(popup, c.byref(bounds))
        cropped = ImageGrab.grab((bounds.left, bounds.top, bounds.right, bounds.bottom), all_screens=True)
        cropped.save(out)
        menu = send(popup, 0x01E1, 0, 0)  # MN_GETHMENU, native menu window.
        count = api(user, "GetMenuItemCount", c.c_int, ptr)(menu)
        get_string = api(user, "GetMenuStringW", c.c_int, ptr, w.UINT, w.LPWSTR, c.c_int, w.UINT)
        for item in range(count):
            title = c.create_unicode_buffer(128)
            get_string(menu, item, title, len(title), 0x0400)  # MF_BYPOSITION
            if title.value == "Zurück zur Erde":
                break
        else:
            raise AssertionError("Earth item missing from Cosmic Explorer tray menu")
        get_item_rect = api(user, "GetMenuItemRect", w.BOOL, ptr, ptr, w.UINT, c.POINTER(w.RECT))
        assert get_item_rect(None, menu, item, c.byref(bounds))
        cursor_to((bounds.left + bounds.right) // 2, (bounds.top + bounds.bottom) // 2)
        mouse(0x0002, 0, 0, 0, 0)
        mouse(0x0004, 0, 0, 0, 0)
        until(lambda: find("#32768", None) != popup, "Earth menu selection")
    finally:
        if find("#32768", None) == popup:
            keys(0x1B)
        cursor_to(restore.x, restore.y)
    return opened


def run(folder, out, annular=False, stage=""):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    assert not find("PaperEngine.Manager", None) and not find("PaperEngine.Spanning.Controller", None)
    observer_file = Path(os.environ["LOCALAPPDATA"]) / "PaperEngine" / "observer-site.json"
    if stage == "location":
        assert not observer_file.exists(), "Use a clean observer store for the public-coordinate smoke test"
    out.mkdir(parents=True, exist_ok=True)
    profile = Path(__file__).resolve().parents[2] / "examples/calibration-27g2g8-wave.json"
    config = json.loads(profile.read_text(encoding="utf-8-sig"))
    config["schemaVersion"] = 2
    config["animation"] = {"type": "solar_explorer", "generatorVersion": 1, "focusBody": 0,
                           "galacticTarget": 5, "logDistance": 18.19, "yaw": -23., "pitch": 33.,
                           "epochDay": 9800., "daysPerSecond": 0.}
    config_path = out / "test-config.json"
    config_path.write_text(json.dumps(config), encoding="utf-8")
    exe = folder / "PaperEngine.exe"
    runtime = subprocess.Popen([exe, "--config", config_path, "--log", out / "runtime.log", "--profile-animation"])
    manager = exposure = None

    def open_manager():
        nonlocal manager
        manager = subprocess.Popen([folder / "PaperEngine.Manager.exe"])
        root = until(lambda: find("PaperEngine.Manager", None), "manager")
        position = api(user, "SetWindowPos", w.BOOL, ptr, ptr, c.c_int, c.c_int, c.c_int, c.c_int, w.UINT)
        assert position(root, -1, 100, 60, 1300, 900, 0x0040)
        until(lambda: includes(root, "Desktop verbunden"), "manager IPC")
        command(root, 144)
        until(lambda: includes(root, "Cosmic Explorer") and image(root), "Explorer preview", 15)
        return root

    def jump(root, row, expected, screenshot=None):
        trigger = until(lambda: find_child(root, None, "Button", "Ereignisse …"), "event button")
        previous = state()["simulationDayTDB"]
        assert post(trigger, 0x00F5, 0, 0)  # BM_CLICK
        dialog = until(lambda: find("#32770", "Astronomische Ereignisse"), "event dialog")
        enabled = api(user, "IsWindowEnabled", w.BOOL, ptr)
        assert not enabled(get_control(dialog, 1))
        event_list = get_control(dialog, 741)
        assert send(event_list, 0x018B, 0, 0) == (2 if annular else 1)  # LB_GETCOUNT
        send(event_list, 0x0186, row, 0)
        send(dialog, 0x0111, 741 | 1 << 16, event_list)
        assert enabled(get_control(dialog, 1)) and state()["simulationDayTDB"] == previous
        if screenshot:
            assert not includes(root, expected)
            rect = w.RECT()
            assert client_rect(dialog, c.byref(rect))
            time.sleep(.2)
            read_window(dialog, rect.right, rect.bottom).save(out / screenshot)
        command(dialog, 1)
        until(lambda: includes(root, expected) and includes(root, "Wiedergabe"), "paused maximum")

    def set_time(root, date, value):
        command(root, 143)
        clock = until(lambda: find("#32770", "Astronomische Zeit"), "astronomical clock")
        set_text(get_control(clock, 705), value)
        command(clock, 706)
        until(lambda: includes(root, f"{date}  {value}") and includes(root, "Wiedergabe"), "paused manual time")
        command(clock, 2)

    def play(root, speed="1000"):
        factor = get_control(root, 147)
        set_text(find_child(factor, None, "Edit", None), speed)
        assert post(find_child(root, None, "Button", "Wiedergabe"), 0x00F5, 0, 0)
        until(lambda: includes(root, speed + "×"), "clock playback")

    def event_panel(root):
        trigger = until(lambda: find_child(root, None, "Button", "Ereignisse …"), "event button")
        assert post(trigger, 0x00F5, 0, 0)
        return until(lambda: find("#32770", "Astronomische Ereignisse"), "timeline panel")

    def select_event(panel, row):
        box = get_control(panel, 741)
        send(box, 0x0186, row, 0)
        send(panel, 0x0111, 741 | 1 << 16, box)

    def capture_panel(panel, name):
        rect = w.RECT()
        assert client_rect(panel, c.byref(rect))
        read_window(panel, rect.right, rect.bottom).save(out / name)

    def scrub(panel, position):
        slider = get_control(panel, 743)
        bounds = w.RECT()
        assert window_rect(slider, c.byref(bounds))
        y = (bounds.top + bounds.bottom) // 2
        x = lambda p: bounds.left + 12 + round((bounds.right - bounds.left - 24) * p / 4096)
        cursor_to(x(send(slider, 0x0400, 0, 0)), y)  # TBM_GETPOS
        mouse(0x0002, 0, 0, 0, 0)
        try:
            time.sleep(.045)
            cursor_to(x(position), y)
            time.sleep(.12)
        finally:
            mouse(0x0004, 0, 0, 0, 0)

    try:
        until(lambda: state().get("sessionOnly") and state()["mode"] == "wallpaper", "isolated wallpaper")
        until(lambda: len(view_windows(runtime.pid)) == 3, "three calibrated wallpaper outputs")
        exposure = subprocess.Popen([sys.executable, "-B", Path(__file__).with_name("expose_desktop.py"),
                                     str(runtime.pid), out, "55"])
        until(lambda: (out / "expose.ready").exists(), "temporary desktop exposure")
        print("Desktop exposure " + (out / "expose.ready").read_text(encoding="ascii"), flush=True)
        root = open_manager()
        post(root, 0x10, 0, 0)
        manager.wait(5)
        time.sleep(.8)
        before = state()
        assert before["config"]["animation"]["galacticTarget"] == 5 and before["fps"] == 30
        save_desktop(runtime, out, "01-andromeda-desktop.png")
        method = tray_earth(runtime.pid, out / "02-tray-menu.png")
        after = until(lambda: (s := state()) and s["cameraRevision"] > before["cameraRevision"] and s, "tray Earth camera")
        assert not find("PaperEngine.Manager", None)
        values = after["config"]["animation"]
        assert values["focusBody"] == 3 and values["galacticTarget"] == 0 and values["focusSatellite"] == 0
        assert values["yaw"] == 0. and values["pitch"] == 18.
        for field in ("simulationDayTDB", "presetId", "profileId", "storeRevision", "topologyVersion"):
            assert before[field] == after[field], field
        time.sleep(6.6)  # Allow the existing three-leg Andromeda flight to settle.
        save_desktop(runtime, out, "03-earth-desktop.png")
        print(f"Tray Earth return via {method}, three outputs, clock/preset/profile/topology retained.", flush=True)

        root = open_manager()
        april_maximum = "2024-04-08  18:17:20"
        if stage == "location":
            liberty, sydney = (40.6892, -74.0445), (-33.8598, 151.2050)
            stable = state()

            def open_site():
                button = find_child(root, None, "Button", "Mein Standort …")
                assert button and post(button, 0x00F5, 0, 0)
                return until(lambda: find("#32770", "Mein Standort"), "observer dialog")

            def save_site(dialog, site):
                for id, value in zip((761, 762), site):
                    set_text(get_control(dialog, id), str(value))
                command(dialog, 764)
                def saved():
                    if not observer_file.is_file():
                        return False
                    value = json.loads(observer_file.read_text(encoding="utf-8"))
                    return (value["latitude"], value["longitude"]) == site
                until(lambda: text(get_control(dialog, 763)) == "Quelle: manueller Ort" and saved(),
                      "manual position active")

            def sky(site, command_id, file):
                dialog = open_site()
                save_site(dialog, site)
                command(dialog, command_id)
                command(dialog, 2)
                time.sleep(1.)
                capture_preview(root).save(out / file)

            dialog = open_site()
            save_site(dialog, liberty)
            capture_panel(dialog, "04-manual-location.png")
            command(dialog, 2)
            post(root, 0x10, 0, 0)
            manager.wait(6)
            root = open_manager()
            dialog = open_site()
            assert tuple(float(text(get_control(dialog, id))) for id in (761, 762)) == liberty
            assert send(get_control(dialog, 768), 0x00F0, 0, 0) == 0  # Live is off after restart.
            command(dialog, 2)
            panel = event_panel(root)
            select_event(panel, 4)
            command(panel, 1)
            instant = "2020-12-21  18:21:06"
            until(lambda: includes(root, instant), "conjunction event time")
            command(panel, 2)
            dialog = open_site()
            command(dialog, 766)
            command(dialog, 2)
            time.sleep(7.)  # Allow the solar system flight to settle.
            assert includes(root, instant)
            globe = capture_preview(root).convert("RGB")
            globe.save(out / "05-liberty-earth-marker.png")
            marker = next(((i % globe.width, i // globe.width) for i, (r,g,b) in enumerate(globe.getdata())
                           if g>156 and b>140 and g-r>45 and g>=b), None)
            assert marker is not None, "No site marker in the rendered Earth"
            preview = find_child(root, None, "STATIC", "ASCII preview")
            # Invoke the context menu on the actual marker pixel.
            x,y = marker
            assert post(preview, 0x0205, 0, x | y << 16)
            popup = until(lambda: (win := find("#32768", None)) and process(win)==manager.pid and win,
                          "Earth marker context menu")
            rect = w.RECT()
            assert window_rect(popup, c.byref(rect))
            time.sleep(.2)
            ImageGrab.grab((rect.left,rect.top,rect.right,rect.bottom), all_screens=True).save(out / "06-marker-menu.png")
            menu = send(popup, 0x01E1, 0, 0)
            item = api(user, "GetMenuItemRect", w.BOOL, ptr, ptr, w.UINT, c.POINTER(w.RECT))
            assert item(None, menu, 0, c.byref(rect))
            cursor_to((rect.left+rect.right)//2, (rect.top+rect.bottom)//2)
            mouse(0x0002, 0, 0, 0, 0)
            mouse(0x0004, 0, 0, 0, 0)
            until(lambda: includes(root, "Himmel von hier") and includes(root, "Geometrischer Horizont"), "marker sky action")
            panel = event_panel(root)
            select_event(panel, 4)
            command(panel, 1)
            until(lambda: includes(root, instant) and includes(root, "+27.979°"), "Jupiter above Liberty Island horizon")
            command(panel, 2)
            capture_preview(root).save(out / "07-liberty-local-sky.png")
            capture_panel(root, "07a-liberty-readout.png")
            sky(sydney, 767, "08-sydney-local-sky.png")
            until(lambda: includes(root, "Unter dem Horizont") and includes(root, "-26.488°"), "Sydney Jupiter is below horizon")
            assert includes(root, instant)
            capture_panel(root, "08a-sydney-readout.png")
            position_revision=state()["configRevision"]
            command(root, 109)
            applied = until(lambda: (s := state()) and s["configRevision"] > position_revision and
                            s["config"]["animation"]["siteView"] == 2 and s, "Apply local sky")
            assert applied["presetId"] == stable["presetId"] and applied["profileId"] == stable["profileId"]
            assert "latitude" not in json.dumps(applied) and "longitude" not in json.dumps(applied)
            save_desktop(runtime, out, "09-sydney-wallpaper.png", minimum_content=1)
            panel=event_panel(root)
            select_event(panel, 4)
            scrub(panel, 3100)
            until(lambda: not includes(root, instant) and includes(root, "Wiedergabe"), "paused local event scrub")
            assert includes(root, "Himmel von hier") and state()["configRevision"] == applied["configRevision"]
            command(panel, 2)
            earth = find_child(root, None, "Button", "Zur Erde")
            assert earth and post(earth, 0x00F5, 0, 0)
            until(lambda: not includes(root, "Himmel von hier") and includes(root, "Durchmesser"), "return to globe")
            dialog = open_site()
            assert tuple(float(text(get_control(dialog, id))) for id in (761, 762)) == sydney
            command(dialog, 766)
            command(dialog, 2)
            time.sleep(4.)
            capture_preview(root).save(out / "10-sydney-earth-marker.png")
            assert state()["configRevision"] == applied["configRevision"]
            command(root, 109)
            until(lambda: (s := state()) and s["configRevision"] > applied["configRevision"] and
                  s["config"]["animation"]["siteView"] == 1, "Apply site globe")
            save_desktop(runtime, out, "11-site-earth-wallpaper.png")
            dialog = open_site()
            command(dialog, 765)
            until(lambda: not observer_file.exists(), "remove the public test location")
            command(dialog, 2)
            log = (out / "runtime.log").read_text(encoding="utf-8")
            assert all(str(n) not in log for n in (*liberty,*sydney))
            print("Manual location, restart, marker menu, two local skies, event scrub, Apply and removal passed.",
                  flush=True)
            return
        if stage == "solar-timeline":
            panel = event_panel(root)
            stable = state()
            select_event(panel, 0)
            assert includes(panel, "Globale Kontakte (UTC)") and includes(panel, "Vorschau unverändert")
            assert not includes(root, "2024-04-08")
            command(panel, 1)
            until(lambda: includes(root, april_maximum), "2024 maximum")
            time.sleep(1.7)
            capture_panel(panel, "04-solar-timeline.png")
            maximum_frame = capture_preview(root)
            maximum_frame.save(out / "05-april-maximum.png")
            track = get_control(panel, 749)
            send(track, 0x00F1, 1, 0)  # BM_SETCHECK
            command(panel, 749)
            marked = until(lambda: (frame := capture_preview(root)) and
                           ImageChops.difference(maximum_frame.convert("RGB"),
                                                 frame.convert("RGB")).getbbox() and frame, "shadow path changes pixels")
            marked.save(out / "06-april-track.png")
            scrub(panel, 900)
            until(lambda: not includes(root, april_maximum) and includes(root, "Wiedergabe"), "paused scrub")
            cursor = get_control(panel, 744)
            paused = text(cursor)
            command(panel, 748)
            until(lambda: text(cursor) > paused, "forward timeline playback")
            command(panel, 747)
            until(lambda: includes(root, "Wiedergabe"), "paused after forward")
            paused = text(cursor)
            command(panel, 746)
            until(lambda: text(cursor) < paused, "reverse timeline playback")
            select_event(panel, 1)
            assert includes(root, "2024-04-08") and not includes(root, "2027-02-06")
            scrub(panel, 2200)
            until(lambda: includes(root, "2027-02-06") and includes(root, "Wiedergabe"), "2027 pause at slider")
            time.sleep(1.8)
            capture_panel(panel, "07-annular-timeline.png")
            capture_preview(root).save(out / "08-annular-scrub.png")
            assert stable["configRevision"] == state()["configRevision"]
            command(root, 109)
            until(lambda: (s := state()) and s["configRevision"] > stable["configRevision"] and
                  s["config"]["animation"]["eclipseTrack"] and s, "explicit Apply of timeline and track")
            print("Both solar timelines, preview-only scrub, both playback directions and explicit Apply passed.",
                  flush=True)
            return
        if stage == "lunar":
            panel = event_panel(root)
            stable = state()
            select_event(panel, 2)
            assert includes(panel, "Kernschatten: Eintritt") and includes(panel, "Totalität: Beginn")
            assert not includes(root, "2022-11-08")
            command(panel, 1)
            until(lambda: includes(panel, "UTC · Totalität") and includes(root, "Wiedergabe"), "lunar maximum")
            time.sleep(4.0)
            capture_panel(panel, "04-lunar-contacts.png")
            capture_preview(root).save(out / "05-lunar-totality.png")
            scrub(panel, 1200)
            until(lambda: includes(panel, "UTC · teilweise im Kernschatten"), "partial lunar eclipse")
            time.sleep(.15)
            capture_preview(root).save(out / "06-lunar-umbra.png")
            scrub(panel, 400)
            until(lambda: includes(panel, "UTC · Halbschatten"), "penumbral lunar eclipse")
            time.sleep(.15)
            capture_preview(root).save(out / "07-lunar-penumbra.png")
            set_time(root, "2022-11-08", "15:00:00")
            until(lambda: includes(panel, "UTC · außerhalb"), "Moon outside eclipse")
            capture_preview(root).save(out / "08-lunar-outside.png")
            scrub(panel, 1200)
            until(lambda: includes(panel, "UTC · teilweise im Kernschatten"), "return to partial lunar eclipse")
            assert stable["configRevision"] == state()["configRevision"]
            command(root, 109)
            until(lambda: (s := state()) and s["configRevision"] > stable["configRevision"] and
                  s["config"]["animation"]["focusBody"] == 4 and s, "Apply Moon scene")
            post(root, 0x10, 0, 0)
            manager.wait(5)
            time.sleep(4.0)
            save_desktop(runtime, out, "09-lunar-wallpaper.png")
            print("Lunar phase markers, all shadow phases, outside-window image and Apply passed.", flush=True)
            return
        if stage == "planets":
            panel = event_panel(root)
            stable = state()
            select_event(panel, 3)
            assert includes(panel, "180° Unterschied") and includes(panel, "Zeitfenster (UTC)")
            assert not includes(root, "2025-09-21")
            command(panel, 1)
            until(lambda: includes(root, "2025-09-21  05:45:38"), "Saturn opposition")
            time.sleep(.5)
            capture_panel(panel, "04-opposition-timeline.png")
            capture_preview(root).save(out / "05-saturn-from-earth.png")
            select_event(panel, 4)
            assert includes(panel, "Minimum der scheinbaren Winkeldistanz") and includes(panel, "6.106")
            assert includes(root, "2025-09-21") and not includes(root, "2020-12-21")
            command(panel, 1)
            until(lambda: includes(root, "2020-12-21  18:21:06"), "Jupiter Saturn closest approach")
            cursor = get_control(panel, 744)
            stamp = until(lambda: (value := text(cursor)) and "21.12.2020" in value and value, "conjunction cursor")
            time.sleep(.5)
            capture_panel(panel, "06-conjunction-timeline.png")
            earth_frame = capture_preview(root)
            earth_frame.save(out / "07-conjunction-from-earth.png")
            command(panel, 751)
            until(lambda: text(get_control(panel, 751)) == "Erdsicht", "system perspective switch")
            time.sleep(4.)
            system_frame = capture_preview(root)
            system_frame.save(out / "08-conjunction-system.png")
            assert text(cursor) == stamp and ImageChops.difference(
                earth_frame.convert("RGB"), system_frame.convert("RGB")).getbbox()
            command(panel, 751)
            until(lambda: text(get_control(panel, 751)) == "Systemansicht", "return to Earth perspective")
            assert text(cursor) == stamp and stable["configRevision"] == state()["configRevision"]
            command(root, 109)
            applied = until(lambda: (s := state()) and s["configRevision"] > stable["configRevision"]
                            and s["config"]["animation"]["planetObservation"] == 2 and s, "Apply geocentric view")
            assert applied["config"]["animation"]["daysPerSecond"] == 0.
            post(root, 0x10, 0, 0)
            manager.wait(5)
            time.sleep(.8)
            save_desktop(runtime, out, "09-conjunction-wallpaper.png", minimum_content=1)
            print("Saturn and pair from Earth, system view at the same time and explicit Apply passed.", flush=True)
            return
        if annular:
            jump(root, 1, "2027-02-06  15:59:", "04-event-list.png")
            time.sleep(1.9)
            maximum = capture_preview(root)
            maximum.save(out / "05-annular-maximum.png")
            play(root)
            time.sleep(1.15)
            moving = capture_preview(root)
            moving.save(out / "06-annular-moving.png")
            assert ImageChops.difference(maximum.convert("RGB"), moving.convert("RGB")).getbbox()
            set_time(root, "2027-02-06", "20:00:00")
            capture_preview(root).save(out / "07-annular-outside.png")
            set_time(root, "2027-02-06", "16:07:10")
            capture_preview(root).save(out / "08-annular-160710-utc.png")
            revision = state()["configRevision"]
            command(root, 109)
            confirmed = until(lambda: (s := state()) and s["configRevision"] > revision and s, "Apply at 16:07:10")
            instant = datetime(2027, 2, 6, 16, 7, 10, tzinfo=timezone.utc)
            j2000 = datetime(2000, 1, 1, 12, 0, tzinfo=timezone.utc)
            assert abs(confirmed["simulationDayTDB"] * 86400 - (instant - j2000).total_seconds() - 69.184) < .01
            assert confirmed["jplPositions"] and confirmed["config"]["animation"]["focusBody"] == 3
            assert confirmed["config"]["animation"]["daysPerSecond"] == 0.
            post(root, 0x10, 0, 0)
            manager.wait(5)
            time.sleep(1.9)
            save_desktop(runtime, out, "09-annular-wallpaper.png")
            root = open_manager()
            jump(root, 0, april_maximum)
            time.sleep(1.9)
            capture_preview(root).save(out / "10-total-2024-regression.png")
            print("Both event entries, annular playback, outside-window time, Wallpaper Apply at 16:07:10 UTC "
                  "and the 2024 jump passed.", flush=True)
            return

        jump(root, 0, april_maximum, "04-event-list.png")
        time.sleep(1.9)
        maximum = capture_preview(root)
        maximum.save(out / "05-eclipse-maximum.png")
        revision = state()["configRevision"]
        command(root, 109)
        at_maximum = until(lambda: (s := state()) and s["configRevision"] > revision and
                           8864.26 < s["simulationDayTDB"] < 8864.27 and s, "Apply confirmed at the eclipse")
        assert at_maximum["jplPositions"] and at_maximum["config"]["animation"]["focusBody"] == 3
        play(root)
        time.sleep(1.15)
        moving = capture_preview(root)
        moving.save(out / "06-eclipse-moving.png")
        assert ImageChops.difference(maximum.convert("RGB"), moving.convert("RGB")).getbbox()
        set_time(root, "2024-04-08", "22:00:00")
        outside = capture_preview(root)
        outside.save(out / "07-outside-window.png")
        assert ImageChops.difference(moving.convert("RGB"), outside.convert("RGB")).getbbox()
        print("Selection without jump, paused maximum, native playback, moving render and outside-window time passed.",
              flush=True)

        jump(root, 0, april_maximum)
        play(root, "100")
        revision = state()["configRevision"]
        command(root, 109)
        until(lambda: (s := state()) and s["configRevision"] > revision and
              s["config"]["animation"]["daysPerSecond"] > 0, "wallpaper eclipse playback")
        post(root, 0x10, 0, 0)
        manager.wait(5)
        time.sleep(.6)
        save_desktop(runtime, out, "08-eclipse-desktop.png")
        subprocess.run([exe, "--stats"], check=True, timeout=5)
        time.sleep(4)
        subprocess.run([exe, "--stats"], check=True, timeout=5)
        stats = [line for line in (out / "runtime.log").read_text(encoding="utf-8").splitlines()
                 if " sample frames=" in line]
        print(stats[-1], flush=True)
    finally:
        if manager and manager.poll() is None:
            # The test owns this session-only draft.
            post(find("PaperEngine.Manager", None), 0x10, 0, 0)
            try:
                manager.wait(2)
            except subprocess.TimeoutExpired:
                prompt = find("#32770", "PaperEngine")
                if prompt and process(prompt) == manager.pid:
                    command(prompt, 1)
                try:
                    manager.wait(4)
                except subprocess.TimeoutExpired:
                    manager.terminate()
                    manager.wait(4)
        if exposure:
            (out / "expose.stop").touch()
            exposure.wait(6)
        if runtime.poll() is None:
            subprocess.run([exe, "--stop"], check=True, timeout=7)
            runtime.wait(7)
        if stage == "location" and observer_file.is_file():
            saved = json.loads(observer_file.read_text(encoding="utf-8"))
            if (saved.get("latitude"), saved.get("longitude")) in ((40.6892,-74.0445),(-33.8598,151.2050)):
                observer_file.unlink()


if __name__ == "__main__":
    args = sys.argv[3:]
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), "--annular" in args,
        args[args.index("--stage")+1] if "--stage" in args else "")
