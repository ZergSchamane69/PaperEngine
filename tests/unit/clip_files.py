import json
from pathlib import Path
import subprocess
import sys
import tempfile


def run(tool, fixture, folder):
    clip = folder / "clip.json"
    end = folder / "roundtrip"
    rebuilt = folder / "rebuilt.json"
    payload = {"schemaVersion": 1, "width": 4, "height": 2,
               "metadata": {"title": "Überflug"},
               "frames": [{"durationMs": 80, "rows": [" /\\ ", "/__\\"]},
                          {"durationMs": 120, "rows": ["    ", '(") ']}]}
    clip.write_text(json.dumps(payload), encoding="utf-8")
    subprocess.run([fixture, clip, "ok"], check=True)
    subprocess.run([sys.executable, "-B", tool, "unpack", clip, end], check=True)
    txt = end / "frame-0001.txt"
    txt.write_bytes(txt.read_bytes().replace(b"\n", b"\r\n"))
    subprocess.run([sys.executable, "-B", tool, "pack", end / "manifest.json", rebuilt], check=True)
    assert json.loads(rebuilt.read_text(encoding="utf-8")) == payload
    txt.write_text(" /\\ \n\n", encoding="utf-8")
    assert subprocess.run([sys.executable, "-B", tool, "pack", end / "manifest.json", rebuilt],
                          capture_output=True).returncode == 2
    subprocess.run([sys.executable, "-B", tool, "pack", end / "manifest.json", rebuilt, "--pad"], check=True)
    assert json.loads(rebuilt.read_text(encoding="utf-8"))["frames"][0]["rows"][1] == "    "
    bad = [
        dict(payload, width=2147483647, height=2147483647), dict(payload, width=1.5),
        dict(payload, frames=[]), dict(payload, schemaVersion=2), dict(payload, metadata={"x":3}),
        dict(payload, frames=[{"durationMs": 0, "rows":["    ","    "]}]),
        dict(payload, frames=[{"durationMs": 50, "rows":["a⚑  ","    "]}]),
        dict(payload, frames=[{"durationMs": 50, "rows":["    "]}]),
        dict(payload, frames=[{"durationMs": 2**53 - 1, "rows":["    ","    "]}]*2),
    ]
    for document in bad:
        clip.write_text(json.dumps(document), encoding="utf-8")
        subprocess.run([fixture, clip, "bad"], check=True)
    clip.write_text(json.dumps(payload), encoding="utf-8")
    subprocess.run([fixture, clip, "limit"], check=True)


with tempfile.TemporaryDirectory() as directory:
    run(Path(sys.argv[1]), Path(sys.argv[2]), Path(directory))
