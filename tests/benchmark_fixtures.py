"""Generate the deterministic PaperEngine v0.2.0 benchmark scenes."""
import argparse
import json
from pathlib import Path
import random


def generate(directory):
    directory.mkdir(parents=True, exist_ok=False)
    rng = random.Random(20)

    def write(name, payload):
        (directory / f"020-{name}.json").write_text(json.dumps(payload), encoding="utf-8")

    def config(name, source, **options):
        write(name, {"schemaVersion": 1, "animation": {"type": source, **options}})

    def clip(name, width, height, durations):
        frames = [
            {"durationMs": ms,
             "rows": ["".join(rng.choices("@#O%X+:=.-abcdefgh", k=width))
                      for _ in range(height)]}
            for ms in durations
        ]
        content = {"schemaVersion": 1, "width": width, "height": height, "frames": frames}
        write(f"{name}-content", content)
        return content

    config("wave", "wave")
    config("torus", "torus", originCell=[-70, -18], sizeCells=[160, 90])
    dense = clip("dense", 160, 90, [17, 17, 16] * 20)
    clip("static", 160, 90, [80])
    clip("spanning", 600, 129, [180, 220, 300])
    for frame in dense["frames"]:
        frame["durationMs"] = 16
    write("cap-content", dense)
    for name in ("dense", "static", "cap"):
        config(name, "clip", file=f"020-{name}-content.json", originCell=[-40, -15])
    config("spanning", "clip", file="020-spanning-content.json", originCell=[-120, -62])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    generate(parser.parse_args().directory)
