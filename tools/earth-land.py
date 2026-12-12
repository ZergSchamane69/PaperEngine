"""Generate the embedded 1-degree land mask from Natural Earth 110m Land GeoJSON."""
import json
from pathlib import Path
import sys


def rasterize(data):
    rows = [bytearray(45) for _ in range(180)]
    for feature in data["features"]:
        geometry = feature["geometry"]
        polygons = geometry["coordinates"]
        if geometry["type"] == "Polygon":
            polygons = [polygons]
        for rings in polygons:
            edges = [
                (a, b) for ring in rings for a, b in zip(ring, ring[1:])
                if a[1] != b[1]
            ]
            for row, bits in enumerate(rows):
                latitude = 89.5 - row
                crossings = sorted(
                    a[0] + (latitude - a[1]) * (b[0] - a[0]) / (b[1] - a[1])
                    for a, b in edges if min(a[1], b[1]) <= latitude < max(a[1], b[1])
                )
                assert len(crossings) % 2 == 0
                for left, right in zip(crossings[::2], crossings[1::2]):
                    for column in range(max(0, int(left + 180.5)), min(360, int(right + 180.5))):
                        bits[column // 8] |= 1 << (column % 8)
    return b"".join(rows)


if __name__ == "__main__":
    source, destination = map(Path, sys.argv[1:])
    values = rasterize(json.loads(source.read_text(encoding="utf-8")))
    lines = [
        "#pragma once", "#include <array>", "#include <cstdint>", "",
        "namespace paper {",
        "// Natural Earth v5.1.2, ne_110m_land. Row 0 is the northernmost latitude.",
        "// Each row covers -180 to 180 degrees eastwards, with one bit per cell.",
        "inline constexpr std::array<std::uint8_t, 45 * 180> earthLand{",
    ]
    lines.extend("    " + ", ".join(f"0x{b:02x}" for b in values[i:i+15]) + ","
                 for i in range(0, len(values), 15))
    destination.write_text("\n".join(lines + ["};", "}", ""]), encoding="ascii")
