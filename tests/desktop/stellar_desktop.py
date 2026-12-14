"""Use the native Explorer destination control with a session-only wallpaper."""
from ctypes import byref, c_int
from pathlib import Path
import subprocess
import sys
import time

from desktop_probe import api, find, ptr, user, view_windows, w
from manager_integration import (command, find_child, get_control, image, includes,
                                 labels, post, raw_pipe, set_text, text, until)
from offset_preview import client_rect
from planet_desktop import read_window
from portable_release import state


def run(folder, evidence):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    assert not find("PaperEngine.Manager", None) and not find("PaperEngine.Spanning.Controller", None)
    evidence.mkdir(parents=True, exist_ok=True)
    runtime = folder / "PaperEngine.exe"
    config = Path(__file__).resolve().parents[2] / "examples/calibration-27g2g8-wave.json"
    app = subprocess.Popen([runtime, "--config", config, "--log", evidence / "wallpaper.log"])
    manager = None
    root = None
    try:
        until(lambda: state().get("sessionOnly"), "isolated wallpaper")
        until(lambda: len(view_windows(app.pid)) == 3, "three wallpaper windows")
        displays = raw_pipe("GetTopology")["views"]
        assert len(displays) == 3 and max(view["dpi"] for view in displays) == 144
        manager = subprocess.Popen([folder / "PaperEngine.Manager.exe"])
        root = until(lambda: find("PaperEngine.Manager", None), "native manager")
        position = api(user, "SetWindowPos", w.BOOL, ptr, ptr, c_int, c_int, c_int, c_int, w.UINT)
        position(root, -1, 100, 60, 1300, 900, 0x0040)
        until(lambda: includes(root, "Desktop verbunden"), "runtime connection")
        command(root, 144)
        until(lambda: includes(root, "Cosmic Explorer") and image(root), "Explorer preview", 15)
        edit = find_child(get_control(root, 139), None, "Edit", None)
        assert edit, "Editable destination list"

        def find_target(value, enter=False):
            set_text(edit, value)
            if enter:
                assert post(edit, 0x100, 0x0D, 0)  # Return in the destination edit.
            else:
                command(root, 140)

        def apply_target(target, focus=None):
            revision = state()["configRevision"]
            command(root, 109)
            until(lambda: (current := state())["configRevision"] > revision and
                  (animation := current["config"]["animation"]).get("galacticTarget", 0) == target and
                  (focus is None or animation["focusBody"] == focus), f"Runtime target {target}/{focus}", 12)

        find_target("Sirius")
        until(lambda: includes(root, "Hipparcos") and includes(root, "J1991.25") and includes(root, "2.64 pc"),
              "Sirius name, source, epoch and distance")
        apply_target(10)
        find_target("HIP 32349", enter=True)
        until(lambda: text(edit) == "Sirius A" and includes(root, "HIP 32349"), "HIP alias focus")
        time.sleep(4.5)  # The first interstellar flight must reach Sirius before capture.
        until(lambda: image(root), "rendered Sirius preview")
        rect = w.RECT()
        assert client_rect(root, byref(rect))
        read_window(root, rect.right, rect.bottom).save(evidence / "sirius-manager.png")
        find_target("HIP 000")
        until(lambda: includes(root, "Kein Ziel gefunden"), "unknown identifier feedback")
        find_target("Alpha Centauri AB")
        until(lambda: includes(root, "Doppelstern") and includes(root, "J2019.5"), "AB barycenter")
        apply_target(8)
        for alias, target, spectrum in (("Alpha Centauri A", 15, "G2 V"), ("HIP 71681", 16, "K1 V")):
            find_target(alias)
            until(lambda: spectrum in [label.strip() for label in labels(root)] and
                  includes(root, "Akeson"), f"{alias} panel")
            apply_target(target)
        find_target("Proxima Centauri")
        until(lambda: includes(root, "Gaia DR4") and includes(root, "J2017.5"), "Gaia source and epoch")
        apply_target(7)
        find_target("Proxima - Modellwelt")
        until(lambda: includes(root, "Hypothetische Darstellung") and includes(root, "Nicht beobachtet"),
              "hypothetical world provenance")
        apply_target(12)
        find_target("Sonne")
        apply_target(0, 0)
        command(root, 141)
        apply_target(0, 3)
        print("Native search by name and HIP, AB/A/B/Proxima, provenance, Sun and Earth. Three attached wallpaper windows.")
    finally:
        if root and manager.poll() is None:
            post(root, 0x10, 0, 0)
            try:
                manager.wait(4)
            except subprocess.TimeoutExpired:
                manager.terminate()  # Only the test manager owns this draft.
                manager.wait(5)
        if app.poll() is None:
            subprocess.run([runtime, "--stop"], check=True, timeout=7)
            app.wait(7)


if __name__ == "__main__":
    run(*(Path(path).resolve() for path in sys.argv[1:]))
