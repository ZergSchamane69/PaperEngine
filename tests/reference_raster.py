"""Compare a paused DirectWrite wave to its physically magnified pixels in the same HWND."""

import argparse
import ctypes as c
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile
import time

from desktop_probe import api, find, pid_of, ptr, user, w
from offset_preview import capture, windows


def run(exe):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    if find("PaperEngine.Spanning.Controller", None):
        raise RuntimeError("Close PaperEngine before running this fixture")
    with tempfile.TemporaryDirectory(dir=exe.parent) as tmp:
        folder = Path(tmp)
        layout, cfg, log = (folder / f for f in ("layout.txt", "config.json", "test.log"))
        layout.write_text("target 0 0 1600 900 96 60 1\n")
        config = {"schemaVersion": 1, "animation": {"type": "wave"}}
        cfg.write_text(json.dumps(config))
        proc = subprocess.Popen(
            [exe, "--preview", "--config", cfg, "--log", log, "--seconds", "20"],
            env=dict(os.environ, PAPER_TEST_DISPLAYS=str(layout)),
        )

        def wait_for(marker, pos=0):
            deadline = time.monotonic() + 5
            while proc.poll() is None and time.monotonic() < deadline:
                if log.exists() and marker in log.read_text(encoding="utf8")[pos:]:
                    return
                time.sleep(0.025)
            raise RuntimeError(f"Missing {marker}")

        def control(flag):
            owner = w.DWORD()
            pid_of(find("PaperEngine.Spanning.Controller", None), c.byref(owner))
            if owner.value != proc.pid:
                raise RuntimeError("Fixture lost its controller")
            subprocess.run([exe, flag], check=True)

        def apply():
            cfg.write_text(json.dumps(config))
            start = len(log.read_text(encoding="utf8"))
            control("--apply-config")
            wait_for("config applied", start)
            control("--stats")
            wait_for("sample frames=", start)

        try:
            wait_for("ready mode=preview views=1")
            control("--pause")
            wait_for("state=paused")
            (((width, height), view),) = windows(proc.pid).items()
            # Make the preview's client render one native pixel per world pixel.
            base = {"scale": 1600 / width, "scaleY": 900 / height}
            config["calibration"] = {"target": base}
            apply()
            original = capture(view, width, height)[1]
            reference = memoryview(original).cast("I")
            sx, sy, ox, oy = 1.7, 1.85, 30.36, 45.83
            config["calibration"] = {
                "target": {
                    "scale": sx * base["scale"],
                    "scaleY": sy * base["scaleY"],
                    "offsetX": ox,
                    "offsetY": oy,
                    "referenceRaster": True,
                }
            }
            apply()
            zoom = memoryview(capture(view, width, height)[1]).cast("I")
            xs = [math.floor(ox + (i + 0.5) / sx) for i in range(width)]
            populated = 0
            for j in range(0, height, 3):
                row = math.floor(oy + (j + 0.5) / sy) * width
                expected = [reference[row + x] for x in xs]
                if expected != list(zoom[j * width : (j + 1) * width]):
                    raise AssertionError(f"Wave pixels differ from the reference at row {j}")
                populated += sum((pixel >> 8 & 255) > 65 for pixel in expected)
            if populated < 500:
                raise AssertionError("Too few illuminated wave pixels")
            config["calibration"] = {"target": base}
            apply()
            if capture(view, width, height)[1] != original:
                raise AssertionError("Restoring the original projection changed the paused wave")
        finally:
            if proc.poll() is None:
                control("--stop")
            if proc.wait(timeout=6):
                raise RuntimeError("Fixture exit failed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    run(parser.parse_args().exe.resolve())
