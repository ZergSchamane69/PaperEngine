"""Smoke-test the released ZIP on the current interactive Windows desktop."""
import ctypes as c
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import zipfile

from desktop_probe import api, enum_callback, enum_children, find, name, ptr, user, view_windows, w
from manager_integration import (
    command, find_child, get_control, includes, post, raw_pipe, send, set_text, text, until,
)
from offset_preview import capture, client_rect

CATALOG = {
    "Solar Neighborhood": "solar_explorer", "Inside the Milky Way": "solar_explorer",
    "Milky Way Overview": "solar_explorer", "Local Group": "solar_explorer", "Andromeda": "solar_explorer",
    "Welle": "wave", "Torus": "torus", "Starfield": "starfield", "Particle Flow": "particle_flow",
    "Vortex": "vortex", "Planet": "planet", "Segel": "clip", "Cosmic Explorer": "solar_explorer",
    "Sternenfeld · Blaupause": "starfield", "Sternenfeld · Lichtflug": "starfield",
    "Strömung · Morgendunst": "particle_flow", "Strömung · Ionenstrom": "particle_flow",
    "Vortex · Abendring": "vortex", "Vortex · Glutkern": "vortex", "Vortex · Ominous Core": "vortex",
    "Vortex · Accretion Fury": "vortex", "Vortex · Event Horizon": "vortex",
    "Planet · Blaue Stunde": "planet", "Planet · Nachtpassage": "planet",
    "Mercury – Cratered World": "solar_explorer",
    "Venus – Cloud Veil": "solar_explorer",
    "Earth – Blue Marble (Cosmic Explorer)": "solar_explorer",
    "Mars – Red Planet": "solar_explorer",
    "Jupiter – Great Red Spot": "solar_explorer",
    "Saturn – Ringed Giant": "solar_explorer",
    "Uranus – Ice Giant": "solar_explorer",
    "Neptune – Deep Blue": "solar_explorer",
    "Moon – Lunar Maria": "solar_explorer",
    "Sun – Photosphere": "solar_explorer",
    "Sonnenfinsternis · 8. April 2024": "solar_explorer",
    "Earth – City Lights": "solar_explorer",
    "Earth – Daylight": "planet", "Earth – Blue Marble": "planet", "Earth – Night Edge": "planet",
}


def select(root, title):
    selected = False

    @enum_callback
    def check(child, _):
        nonlocal selected
        if name(child) == "Static" and text(child) == title:
            selected = True
            return False
        return True

    box = get_control(root, 101)
    post(box, 0x100, 0x24, 0)
    for _ in range(send(box, 0x1004, 0, 0)):
        time.sleep(.07)
        enum_children(root, check, 0)
        if selected:
            return
        post(box, 0x100, 0x28, 0)
    raise AssertionError(f"Missing catalog entry {title}")


def rendered(root):
    hwnd = find_child(root, None, "STATIC", "ASCII preview")
    area = w.RECT()
    if hwnd and client_rect(hwnd, c.byref(area)) and area.right and area.bottom:
        data = capture(hwnd, area.right, area.bottom)[1]
        if max(data[1::4]) - min(data[1::4]) > 10:
            return hashlib.sha256(data).hexdigest()


def state():
    try:
        return raw_pipe("GetState")
    except (AssertionError, OSError):
        return {}


def extract(archive, directory):
    names = {"PaperEngine.exe", "PaperEngine.Manager.exe", "paperengine.json", "segel.json",
             "DirectXMath-LICENSE.txt", "README.txt", "ERFA-LICENSE.txt", "SGP4-NOTICE.txt", "horizons-v1.bin"}
    with zipfile.ZipFile(archive) as zip_file:
        assert len(zip_file.namelist()) == len(names) and set(zip_file.namelist()) == names
        assert zip_file.testzip() is None
        zip_file.extractall(directory)
    assert json.loads((directory / "paperengine.json").read_bytes()) == {"fps": 30}
    private_path = str(Path.home())
    for name in names:
        data = (directory / name).read_bytes()
        for marker in (private_path, private_path.replace("\\", "/"), "table-27g2g8", "DISPLAY#GSM7707"):
            assert marker.encode() not in data and marker.encode("utf-16-le") not in data, name


def run(archive, report):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    assert not find("PaperEngine.Manager", None)
    assert not find("PaperEngine.Spanning.Controller", None)
    store = Path(os.environ["LOCALAPPDATA"]) / "PaperEngine.Portable"
    assert not store.exists(), "Use a fresh portable data folder for the first-run smoke test"
    with tempfile.TemporaryDirectory(prefix="PaperEngine Portable Test ") as temporary:
        folder = Path(temporary)
        directory = folder / "Entpackte Ausgabe"
        work = folder / "Fremdes Arbeitsverzeichnis"
        work.mkdir()
        extract(archive, directory)
        exe, manager = directory / "PaperEngine.exe", directory / "PaperEngine.Manager.exe"
        env = dict(os.environ, PATH=str(Path(os.environ["WINDIR"]) / "System32"))

        def start(binary, *args):
            return subprocess.Popen([binary, *args], cwd=work, env=env)

        checked = {}
        entries = {}
        topology = []
        try:
            assert start(exe).wait(6) == 0
            root = until(lambda: find("PaperEngine.Manager", None), "Runtime double-click did not open manager")
            until(lambda: rendered(root), "Offline manager preview did not draw")
            assert not find("PaperEngine.Spanning.Controller", None)
            assert post(root, 0x10, 0, 0)
            until(lambda: not find("PaperEngine.Manager", None), "Offline manager did not close")
            app = start(manager)
            root = until(lambda: find("PaperEngine.Manager", None), "Manager did not start")
            until(lambda: rendered(root), "Offline preview did not draw")
            assert send(get_control(root, 101), 0x1004, 0, 0) == len(CATALOG)
            assert not find("PaperEngine.Spanning.Controller", None)
            checked["bothExecutablesOpenManagerFirst"] = True

            for title, kind in CATALOG.items():
                select(root, title)
                time.sleep(.22)
                frame = until(lambda: rendered(root), f"No preview pixels for {title}")
                revision = state().get("configRevision", 0)
                command(root, 109)
                def applied():
                    reply = state()
                    return reply if reply.get("name") == title and reply.get("configRevision", -1) > revision else None
                reply = until(applied, f"No confirmed desktop apply for {title}")
                assert reply["config"]["animation"]["type"] == kind and reply["profileId"] == "windows"
                assert reply["mode"] == "wallpaper"
                until(lambda: includes(root, "Aktiv · " + title), f"Manager did not acknowledge {title}")
                entries[title] = dict(type=kind, presetId=reply["presetId"], preview=frame)
                if not topology:
                    topology = raw_pipe("GetTopology")["views"]
                    assert topology and all(row["world"] == row["desktop"] for row in topology)
                    owner = w.DWORD()
                    api(user, "GetWindowThreadProcessId", w.DWORD, ptr, c.POINTER(w.DWORD))(
                        find("PaperEngine.Spanning.Controller", None), c.byref(owner))
                    assert len(view_windows(owner.value)) == len(topology)
            checked["explicitActivationOnWindowsGeometry"] = True

            selector = get_control(root, 129)
            send(selector, 0x14E, 1, 0)
            send(root, 0x111, 129 | (1 << 16), selector)
            set_text(get_control(root, 130), "4,6")
            until(lambda: includes(root, "Ungespeicherte Änderungen"), "Parameter edit did not arrive")
            set_text(get_control(root, 121), "Portable Test Planet")
            command(root, 122)
            until(lambda: send(get_control(root, 101), 0x1004, 0, 0) == len(CATALOG) + 1,
                  "Saved preset did not appear")
            select(root, "Portable Test Planet")
            command(root, 109)
            until(lambda: state().get("name") == "Portable Test Planet", "Local preset did not apply")
            assert state()["config"]["animation"]["cameraDistance"] == 4.6
            until(lambda: includes(root, "Aktiv · Portable Test Planet"), "No acknowledgment for saved preset")
            assert post(root, 0x10, 0, 0) and app.wait(6) == 0
            assert find("PaperEngine.Spanning.Controller", None)
            app = start(manager)
            root = until(lambda: find("PaperEngine.Manager", None), "Manager did not reopen")
            until(lambda: includes(root, "Desktop verbunden"), "Reopened manager did not connect")
            select(root, "Portable Test Planet")
            until(lambda: rendered(root), "Saved preset did not render after reopening")
            checked["managerCloseAndPresetReload"] = True
            select(root, "Segel")
            command(root, 109)
            until(lambda: includes(root, "Aktiv · Segel"), "Could not save the bundled clip as active")
            command(root, 108)
            command(root, 125)
            assert app.wait(6) == 0
            until(lambda: not find("PaperEngine.Spanning.Controller", None), "Runtime did not exit")
            assert "ready mode=wallpaper" in (directory / "paperengine.log").read_text(encoding="utf8")
            active = json.loads((store / "active.json").read_bytes())
            assert active["config"]["animation"]["file"] == "segel.json"
            moved = directory.rename(folder / "Verschobene Ausgabe")
            exe = moved / "PaperEngine.exe"
            clip = start(exe, "--desktop", "--seconds", "4")
            until(lambda: state().get("name") == "Segel", "Bundled clip did not load after moving the package")
            assert clip.wait(6) == 0
            assert "animation source=clip" in (moved / "paperengine.log").read_text(encoding="utf8")
            checked["bundledClipAfterMove"] = True
            preview_log = work / "Safe preview.log"
            assert start(exe, "--seconds", "1", "--log", preview_log).wait(6) == 0
            assert "ready mode=preview" in preview_log.read_text(encoding="utf8")
            assert not find("PaperEngine.Spanning.Controller", None)
            checked["explicitShutdownAndCliPreview"] = True
        finally:
            if find("PaperEngine.Spanning.Controller", None):
                start(exe, "--stop").wait(6)
                until(lambda: not find("PaperEngine.Spanning.Controller", None), "Runtime cleanup did not finish")
            if root := find("PaperEngine.Manager", None):
                post(root, 0x10, 0, 0)
                until(lambda: not find("PaperEngine.Manager", None), "Manager cleanup did not finish")
        report.write_text(json.dumps(dict(checks=checked, entries=entries, topology=topology), indent=2, ensure_ascii=False),
                          encoding="utf8")
        print(f"Portable smoke passed on {len(topology)} active Windows outputs with {len(entries)} catalog entries.")


if __name__ == "__main__":
    run(*(Path(argument).resolve() for argument in sys.argv[1:]))
