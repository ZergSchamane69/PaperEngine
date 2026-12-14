"""Opt-in Windows pixel probe on the calibrated three-monitor workstation (requires NumPy).
It samples the native wave at zero plus two frozen phases of its ASCII sampling function.
A live horizontal pan of only the reference viewport exposes identical world columns at 1x.
"""

import argparse
import ctypes as c
import hashlib
import json
import math
from pathlib import Path
import subprocess
import tempfile
import time

import numpy as np
from desktop_probe import api, find, pid_of, ptr, user, view_windows, w
from offset_preview import capture
from physical_seam_probe import DESKTOP, REF_X, REF_Y

RAMP = " .:-=+*#%@"
MODELS = ["#IVM6637#", "#AOC2702#", "#GSM7707#"]
PHASES = (0.0, 0.73, 2.5)
COLUMNS = range(166, 319)
PAN = 1920


def crest(x, t):
    phase = x * 0.038 - t * 1.65
    return 5.7 * math.sin(phase) + 2.6 * math.sin(phase * 1.73 + t * 0.35)


def glyph(x, y, t):
    h = crest(x, t)
    d = (y - math.floor(h) + 3) % 23 - 3
    return RAMP[max(0, 9 - int(abs(d - (h - math.floor(h))) * 2.5))] if d <= 4 else " "


def pixel_edges(a, b, scale, origin, limit):
    return slice(
        max(0, math.ceil((a - origin) * scale - 0.5)), min(limit, math.ceil((b - origin) * scale - 0.5))
    )


def summarize(values):
    a = np.asarray(values)
    return dict(
        mean=float(a.mean()),
        median=float(np.median(a)),
        min=float(a.min()),
        max=float(a.max()),
        maxAbs=float(np.max(np.abs(a))),
        p95Abs=float(np.quantile(np.abs(a), 0.95)),
    )


def band(image, p, x, t, threshold, visible_from=-math.inf):
    ox, oy, sx, sy = p
    # World band number 1 is entirely visible over the sampled span on both displays.
    y = (23 + crest(x, t)) * 20
    rows = pixel_edges(y - 110, y + 110, sy, oy, image.shape[0])
    cols = pixel_edges(max(x * 12 - 1, visible_from), (x + 1) * 12 - 1, sx, ox, image.shape[1])
    region = np.maximum(0, image[rows, cols].astype(float) - 19) / 213
    weights = region.sum(axis=1)
    occupied = np.flatnonzero(np.any(region >= threshold, axis=1))
    if not len(occupied):
        raise RuntimeError("Missing wave band")
    top = (oy + (rows.start + occupied[0]) / sy) / REF_Y
    bottom = (oy + (rows.start + occupied[-1] + 1) / sy) / REF_Y
    center_of_ink = (
        oy + (rows.start + 0.5 + np.average(np.arange(len(weights)), weights=weights)) / sy
    ) / REF_Y
    return dict(
        top=top,
        bottom=bottom,
        mid=(top + bottom) / 2,
        thickness=bottom - top,
        centroid=center_of_ink,
        inkArea=weights.sum() / (sx * sy * REF_X * REF_Y),
    )


def read_frame(views, hashes=None):
    frames = []
    for (l, t, r, b), h in views:
        _, data = capture(h, r - l, b - t)
        if hashes is not None:
            hashes.append(hashlib.sha256(data).hexdigest())
        frames.append(np.frombuffer(data, dtype=np.uint8).reshape(b - t, r - l, 4)[:, :, 1].copy())
    return frames


def pixel_projection(ref, lg, p):
    """Check every overlapping LG pixel, allowing either neighbour at an exact sampling tie."""
    ox, oy, sx, sy = p
    x = ox - PAN + (np.arange(lg.shape[1]) + 0.5) / sx
    y = oy + (np.arange(lg.shape[0]) + 0.5) / sy
    xx = (x >= 0) & (x < ref.shape[1])
    yy = (y >= 0) & (y < ref.shape[0])
    x, y = x[xx], y[yy]
    actual = lg[np.ix_(yy, xx)]
    ix, iy = np.floor(x).astype(int), np.floor(y).astype(int)
    different = ref[np.ix_(iy, ix)] != actual
    rows, cols = np.nonzero(different)
    # At integer world coordinates the two adjacent source pixel centres are equidistant.
    for dy in (-1, 0):
        for dx in (-1, 0):
            j = np.rint(y[rows]).astype(int) + dy
            i = np.rint(x[cols]).astype(int) + dx
            eligible = ((j == iy[rows]) | (np.abs(y[rows] - np.rint(y[rows])) < 1e-7)) & (
                (i == ix[cols]) | (np.abs(x[cols] - np.rint(x[cols])) < 1e-7)
            )
            eligible &= (j >= 0) & (j < ref.shape[0]) & (i >= 0) & (i < ref.shape[1])
            rr, cc = rows[eligible], cols[eligible]
            different[rr, cc] &= ref[j[eligible], i[eligible]] != actual[rr, cc]
    return dict(pixels=actual.size, mismatches=int(different.sum()))


def run(exe, profile, out, current_desk=False):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    if find("PaperEngine.Spanning.Controller", None):
        raise RuntimeError("Close the running instance before starting this desktop probe")
    base = json.loads(profile.read_text(encoding="utf-8-sig"))
    out.mkdir(parents=True, exist_ok=True)
    result = {"exeSHA256": hashlib.sha256(exe.read_bytes()).hexdigest(),
              "profileSHA256": hashlib.sha256(profile.read_bytes()).hexdigest(), "phases": {}}
    lg_height = 389 if current_desk else 340
    lg_width = 389 * 16 / 9 if current_desk else 600
    with tempfile.TemporaryDirectory(dir=exe.parent) as tmp:
        folder = Path(tmp)
        cfg, log = folder / "settings.json", folder / "probe.log"
        cfg.write_text(json.dumps(dict(base, animation={"type": "torus"})))
        app = subprocess.Popen([exe, "--config", cfg, "--log", log, "--seconds", "75"])

        def wait(word, start=0):
            limit = time.monotonic() + 7
            while time.monotonic() < limit and app.poll() is None:
                if log.exists() and word in log.read_text(encoding="utf8")[start:]:
                    return
                time.sleep(0.025)
            raise RuntimeError(f"Missing {word}")

        def ctl(flag):
            owner = w.DWORD()
            pid_of(find("PaperEngine.Spanning.Controller", None), c.byref(owner))
            if owner.value != app.pid:
                raise RuntimeError("Unexpected controller owner")
            subprocess.run([exe, flag], check=True)

        def configure(scene, pan=False):
            obj = json.loads(json.dumps(base))
            obj["animation"] = scene
            if pan:
                obj["calibration"][ids[1]] = {"offsetX": PAN}
            draft = cfg.with_suffix(".draft")
            draft.write_text(json.dumps(obj))
            draft.replace(cfg)
            start = len(log.read_text(encoding="utf8"))
            ctl("--apply-config")
            wait("config applied", start)
            ctl("--stats")
            wait("sample frames=", start)

        try:
            wait("ready mode=wallpaper views=3")
            ctl("--pause")
            wait("state=paused")
            views = sorted(view_windows(app.pid))
            if [r for r, h in views] != DESKTOP:
                raise RuntimeError("Unexpected display layout")
            lines = log.read_text(encoding="utf8").splitlines()
            ids = [
                next(s.split(" id=")[1] for s in lines if " id=" in s and model in s) for model in MODELS
            ]
            # Independent calibrated physical pixel transforms. The input profile is never used as oracle.
            left = (-1096.5301003344482, -577.9264214046823, 1.3528455284552845, 1.3528455284552845)
            middle = (0, 0, 1, 1)
            right = (618 * REF_X, -53 * REF_Y, 3840 / lg_width / REF_X, 2160 / lg_height / REF_Y)
            reference = (PAN, 0, 1, 1)
            result["transforms"] = dict(left=left, middle=middle, right=right)
            result["nativeRects"] = DESKTOP
            if current_desk:
                # Change source while paused to capture the native torus at exactly zero.
                configure({"type": "wave"})
                configure({"type": "torus"})
                result["torusZero"] = []
                torus = read_frame(views, result["torusZero"])
                np.savez_compressed(out / "torus.npz", left=torus[0], middle=torus[1], right=torus[2])
            last_column = 360 if current_desk else 330
            for t in PHASES:
                rows = ["".join(glyph(x, y, t) for x in range(-100, last_column)) for y in range(-40, 75)]
                clip = folder / f"phase-{t}.json"
                clip.write_text(
                    json.dumps(
                        {
                            "schemaVersion": 1,
                            "width": last_column + 100,
                            "height": 115,
                            "frames": [{"durationMs": 100, "rows": rows}],
                        }
                    )
                )
                scene = {"type": "clip", "file": clip.name, "originCell": [-100, -40]}
                if t == 0:
                    configure(scene)
                    clip_hashes = []
                    read_frame(views, clip_hashes)
                    scene = {"type": "wave"}
                configure(scene)
                hashes = []
                frames = read_frame(views, hashes)
                if t == 0 and hashes != clip_hashes:
                    raise RuntimeError("Frozen sample disagrees with actual zero-time wave")
                configure(scene, True)
                overlap = read_frame(views)
                if not np.array_equal(overlap[2], frames[2]):
                    raise RuntimeError("Reference pan changed the held LG image")
                phase = {
                    "hashes": hashes,
                    "thresholds": {},
                    "pixelProjection": pixel_projection(overlap[1], frames[2], right),
                }
                for threshold in (0.10, 0.22, 0.50):
                    ref = [band(overlap[1], reference, x, t, threshold) for x in COLUMNS]
                    lg = [band(frames[2], right, x, t, threshold) for x in COLUMNS]
                    mid = [v["mid"] for v in ref]
                    edge = [v["mid"] for v in lg]
                    phase["thresholds"][str(threshold)] = {
                        "differences": {
                            key: summarize([b[key] - a[key] for a, b in zip(ref, lg)]) for key in ref[0]
                        },
                        "inkRatio": sum(v["inkArea"] for v in lg) / sum(v["inkArea"] for v in ref),
                        "amplitudeHalfRangeMm": [(max(a) - min(a)) / 2 for a in (mid, edge)],
                        "seam": {
                            "AOC159": band(frames[1], middle, 159, t, threshold),
                            "LG165visible": band(frames[2], right, 165, t, threshold),
                            "reference165visible": band(overlap[1], reference, 165, t, threshold, right[0]),
                            "LG166": lg[0],
                            "reference166": ref[0],
                        },
                    }
                phase["sampleRows"] = [
                    dict(
                        x=x,
                        continuousCrestMm=(23 + crest(x, t)) * 20 / REF_Y,
                        ref=band(overlap[1], reference, x, t, 0.22),
                        lg=band(frames[2], right, x, t, 0.22),
                    )
                    for x in COLUMNS
                ]
                result["phases"][str(t)] = phase
                if t == 0:
                    np.savez_compressed(
                        out / "wave.npz",
                        left=frames[0],
                        middle=frames[1],
                        right=frames[2],
                        reference=overlap[1],
                    )
            # Isolated glyphs diagnose ink mass and snapping without neighbouring rows.
            rows = [list(" " * 430) for _ in range(7)]
            for x0 in (-67, 38, 180):
                for i, ch in enumerate(RAMP[1:]):
                    rows[3][x0 + 100 + 3 * i] = ch
            (folder / "ramp.json").write_text(
                json.dumps(
                    {
                        "schemaVersion": 1,
                        "width": 430,
                        "height": 7,
                        "frames": [{"durationMs": 100, "rows": ["".join(r) for r in rows]}],
                    }
                )
            )
            configure({"type": "clip", "file": "ramp.json", "originCell": [-100, 20]})
            images = read_frame(views)
            metrics = {}
            for name, im, p, start in zip(
                ("left", "middle", "right"), images, (left, middle, right), (-67, 38, 180)
            ):
                ox, oy, sx, sy = p
                table = {}
                for i, ch in enumerate(RAMP[1:]):
                    x = (start + 3 * i) * 12
                    y = 23 * 20
                    rs = pixel_edges(y - 3, y + 23, sy, oy, im.shape[0])
                    cs = pixel_edges(x - 5, x + 16, sx, ox, im.shape[1])
                    alpha = np.maximum(0, im[rs, cs].astype(float) - 19) / 213
                    j, k = np.where(alpha >= 0.22)
                    if not len(j):
                        raise RuntimeError(f"Missing {ch}")
                    pitches = {
                        "left": (336 / 1440, 597 / 2560),
                        "middle": (598 / 1920, 336 / 1080),
                        "right": (lg_width / 3840, lg_height / 2160),
                    }
                    px, py = pitches[name]
                    table[ch] = dict(
                        widthMm=float((k.max() - k.min() + 1) * px),
                        heightMm=float((j.max() - j.min() + 1) * py),
                        inkAreaMm2=float(alpha.sum() * px * py),
                        topFromBaselineMm=float((rs.start + j.min() - (y + 15 - oy) * sy) * py),
                    )
                metrics[name] = table
            result["glyphs"] = metrics
        finally:
            if app.poll() is None:
                ctl("--stop")
            if app.wait(6):
                raise RuntimeError("Unclean exit")
        (out / "metrics.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    return result


def verify(result, baseline, current_desk=False):
    pitch_x = (389 * 16 / 9 if current_desk else 600) / 3840
    pitch_y = (389 if current_desk else 340) / 2160
    if current_desk and (result["profileSHA256"] != baseline["profileSHA256"]
                         or result["torusZero"] != baseline["torusZero"]):
        raise AssertionError("Current profile or torus reference changed")
    glyphs = result["glyphs"]
    for char, ref in glyphs["middle"].items():
        for key, limit in (
            ("widthMm", pitch_x),
            ("heightMm", pitch_y),
            ("topFromBaselineMm", pitch_y / 2),
        ):
            if abs(glyphs["right"][char][key] - ref[key]) > limit + 1e-7:
                raise AssertionError(f"Glyph {char} {key} differs beyond pixel rounding")
    for t, phase in result["phases"].items():
        compared = 3 if current_desk else 2
        if phase["hashes"][:compared] != baseline["phases"][t]["hashes"][:compared]:
            raise AssertionError(f"Reference output changed at {t} s")
        allowed = baseline["phases"][t]["pixelProjection"]["mismatches"] if current_desk else 0
        if phase["pixelProjection"]["mismatches"] > allowed:
            raise AssertionError(f"LG pixels differ from the projected AOC reference at {t} s")
        for threshold, measure in phase["thresholds"].items():
            d = measure["differences"]
            for key in ("top", "mid", "bottom", "thickness"):
                limit = pitch_y if key == "thickness" else pitch_y / 2
                if d[key]["maxAbs"] > limit + 1e-7:
                    raise AssertionError(f"{key} outside pixel rounding at {t} s, threshold {threshold}")
                seam = measure["seam"]
                if abs(seam["LG165visible"][key] - seam["reference165visible"][key]) > limit + 1e-7:
                    raise AssertionError(f"Clipped first column {key} outside pixel rounding at {t} s")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("exe", "profile", "out"):
        parser.add_argument(name, type=Path)
    parser.add_argument(
        "--baseline", type=Path, help="Check the previous release capture against the corrected raster"
    )
    parser.add_argument("--current-desk", action="store_true", help="Use the confirmed 389 mm LG geometry")
    args = parser.parse_args()
    result = run(args.exe.resolve(), args.profile.resolve(), args.out.resolve(), args.current_desk)
    if args.baseline:
        verify(result, json.loads(args.baseline.read_text(encoding="utf8")), args.current_desk)
    for t, p in result["phases"].items():
        v = p["thresholds"]["0.22"]
        print(
            t,
            "ink ratio",
            round(v["inkRatio"], 4),
            [(k, round(x["mean"], 4), round(x["maxAbs"], 4)) for k, x in v["differences"].items()],
        )
