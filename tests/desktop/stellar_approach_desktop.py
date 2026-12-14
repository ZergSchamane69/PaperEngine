"""Verify the stellar approach and capture the preserved and new Sirius camera poses."""
from ctypes import byref, c_int
import json
from pathlib import Path
import subprocess
import sys
import time

from desktop_probe import api, find, ptr, user, view_windows, w
from manager_integration import (command, find_child, get_control, image, includes,
                                 labels, post, raw_pipe, send, set_text, until)
from offset_preview import client_rect
from planet_desktop import read_window
from portable_release import state


def run(folder, evidence, reference=False):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    assert not find("PaperEngine.Manager", None) and not find("PaperEngine.Spanning.Controller", None)
    evidence.mkdir(parents=True, exist_ok=True)
    runtime = folder / "PaperEngine.exe"
    config = Path(__file__).resolve().parents[2] / "examples/calibration-27g2g8-wave.json"
    if reference:
        fixture = json.loads(config.read_text(encoding="utf-8-sig"))
        fixture["schemaVersion"] = 2
        fixture["animation"] = {"type": "solar_explorer", "generatorVersion": 1, "focusBody": 0,
                                "galacticTarget": 10, "logDistance": 8.35, "yaw": 30, "pitch": 18}
        config = evidence / "reference-config.json"
        config.write_text(json.dumps(fixture), encoding="utf-8")
    tag = "reference" if reference else "approach"
    app = subprocess.Popen([runtime, "--config", config, "--log", evidence / f"{tag}-runtime.log"])
    manager = None
    root = None
    try:
        until(lambda: state().get("sessionOnly"), "isolated wallpaper")
        until(lambda: len(view_windows(app.pid)) == 3, "three wallpaper windows")
        topology = raw_pipe("GetTopology")["views"]
        assert len(topology) == 3 and max(m["dpi"] for m in topology) == 144
        manager = subprocess.Popen([folder / "PaperEngine.Manager.exe"])
        root = until(lambda: find("PaperEngine.Manager", None), "native manager")
        position = api(user, "SetWindowPos", w.BOOL, ptr, ptr, c_int, c_int, c_int, c_int, w.UINT)
        position(root, -1, 100, 60, 1300, 900, 0x0040)
        until(lambda: includes(root, "Desktop verbunden"), "runtime connection")
        command(root, 144)
        until(lambda: includes(root, "Cosmic Explorer") and image(root), "Explorer preview", 15)
        edit = find_child(get_control(root, 139), None, "Edit", None)
        assert edit

        def capture(name):
            rect = w.RECT()
            assert client_rect(root, byref(rect))
            read_window(root, rect.right, rect.bottom).save(evidence / name)

        def target(name, enter=False):
            set_text(edit, name)
            if enter:
                assert post(edit, 0x100, 0x0D, 0)
            else:
                command(root, 140)

        def apply(check, description):
            revision = state()["configRevision"]
            command(root, 109)
            active = until(lambda: (current := state())["configRevision"] > revision and
                           check(current["config"]["animation"]) and current, description, 10)
            return active["config"]["animation"]

        if reference:
            until(lambda: includes(root, "1.50 AE") and includes(root, "Karte: J2019.5 (fest)"),
                  "reference view matches old field of view and mode")
            capture("sirius-reference-pose.png")
            print("Captured Sirius at logDistance 8.35, yaw 30, pitch 18, same Manager window size.")
            return

        command(root, 141)
        apply(lambda p: p["focusBody"] == 3 and not p.get("galacticTarget"), "Earth start")
        target("HIP 32349", enter=True)
        until(lambda: includes(root, "Hipparcos") and includes(root, "Karte: J2019.5 (fest)"),
              "Sirius catalogue and fixed map readout")
        arriving = time.monotonic()
        sirius = apply(lambda p: p["galacticTarget"] == 10, "Sirius approach")
        until(lambda: time.monotonic() - arriving >= 4.6 and image(root), "settled Sirius frame")
        capture("sirius-system.png")
        preview = find_child(root, None, "STATIC", "ASCII preview")
        rect = w.RECT()
        assert client_rect(preview, byref(rect))
        x, y = rect.right // 2, rect.bottom // 2
        point = lambda a, b: (b << 16) | a
        send(preview, 0x201, 1, point(x, y))
        send(preview, 0x200, 1, point(x + 76, y + 23))
        send(preview, 0x202, 0, point(x + 76, y + 23))
        rotated = apply(lambda p: p["galacticTarget"] == 10 and abs(p["yaw"] - sirius["yaw"]) > 5,
                        "native drag rotates Sirius system")
        capture("sirius-rotated.png")
        send(preview, 0x20A, 120 << 16, 0)
        apply(lambda p: p["galacticTarget"] == 10 and p["logDistance"] < rotated["logDistance"] - .1,
              "native wheel zooms further")
        target("Sirius - Modellwelt")
        until(lambda: includes(root, "Hypothetische Darstellung") and includes(root, "Nicht beobachtet"),
              "model-world provenance")
        apply(lambda p: p["galacticTarget"] == 13, "Sirius model world")

        for name, kind, id_ in (("Alpha Centauri A", "G2 V", 15), ("Alpha Centauri B", "K1 V", 16)):
            target(name)
            until(lambda: kind in labels(root), name)
            apply(lambda p: p["galacticTarget"] == id_, name)
        command(root, 141)
        apply(lambda p: p["focusBody"] == 3 and not p.get("galacticTarget"), "return to Earth")
        until(lambda: not includes(root, "Karte: J2019.5 (fest)") and includes(root, "UTC"),
              "no fixed-map readout on Earth and separate UTC clock", 12)
        print("Earth → HIP 32349 → Sirius → drag → wheel → model world → A / B → Earth. Three attached outputs.")
    finally:
        if root and manager.poll() is None:
            post(root, 0x10, 0, 0)
            try:
                manager.wait(4)
            except subprocess.TimeoutExpired:
                manager.terminate()  # The test process owns the session-only draft.
                manager.wait(5)
        if app.poll() is None:
            subprocess.run([runtime, "--stop"], check=True, timeout=7)
            app.wait(7)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), "--reference" in sys.argv[3:])
