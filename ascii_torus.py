
import math
import os
import shutil
import sys
import time

# -------------------------------
# ASCII WALLPAPER - TORUS DEMO
# -------------------------------

FPS = 60
SPEED = 1.0
RADIUS = 3.0
TUBE = 1
SHADES = " .,:;irsXA253hMHGS#9B&@"

# Vorberechnete Winkel
U = [(math.sin(i * 0.14), math.cos(i * 0.14))
     for i in range(45)]
V = [(math.sin(i * 0.12), math.cos(i * 0.12))
     for i in range(53)]


def render(t, width, height):
    size = width * height
    pixels = [" "] * size
    depth = [0.0] * size

    a = t * 0.75 * SPEED
    b = t * 0.43 * SPEED

    sa, ca = math.sin(a), math.cos(a)
    sb, cb = math.sin(b), math.cos(b)

    scale_x = min(width * 0.48, height * 1.55)
    scale_y = height * 0.72

    for su, cu in U:
        for sv, cv in V:
            ring = RADIUS + TUBE * cv

            x = ring * cu
            y = ring * su
            z = TUBE * sv

            # Rotation um X und Y
            ry = y * ca - z * sa
            rz = y * sa + z * ca

            px = x * cb + rz * sb
            py = ry
            pz = -x * sb + rz * cb

            distance = pz + 5.5
            inv_z = 1.0 / distance

            sx = int(width / 2 + px * inv_z * scale_x)
            sy = int(height / 2 - py * inv_z * scale_y)

            if not (0 <= sx < width and 0 <= sy < height):
                continue

            pos = sy * width + sx

            if inv_z <= depth[pos]:
                continue

            # Oberflächennormale
            nx = cv * cu
            ny = cv * su
            nz = sv

            rny = ny * ca - nz * sa
            rnz = ny * sa + nz * ca

            nnx = nx * cb + rnz * sb
            nny = rny
            nnz = -nx * sb + rnz * cb

            # Gerichtetes Licht
            light = (
                nnx * 0.35
                - nny * 0.45
                - nnz * 0.82
            )

            brightness = max(0.0, min(1.0, light * 0.75 + 0.25))
            index = int(brightness * (len(SHADES) - 1))

            pixels[pos] = SHADES[index]
            depth[pos] = inv_z

    return "\n".join(
        "".join(pixels[y * width:(y + 1) * width])
        for y in range(height)
    )


def main():
    if os.name == "nt":
        os.system("")  # ANSI-Unterstützung

    sys.stdout.write("\033[2J\033[?25l")
    sys.stdout.flush()

    start = time.perf_counter()

    try:
        while True:
            frame_start = time.perf_counter()

            columns, lines = shutil.get_terminal_size((100, 35))
            width = max(10, columns)
            height = max(5, lines - 1)

            t = frame_start - start
            frame = render(t, width, height)

            sys.stdout.write("\033[H" + frame + "\033[J")
            sys.stdout.flush()

            elapsed = time.perf_counter() - frame_start
            time.sleep(max(0.0, 1 / FPS - elapsed))

    except KeyboardInterrupt:
        pass
    finally:
        sys.stdout.write("\033[?25h\033[0m\n")
        sys.stdout.flush()


if __name__ == "__main__":
    main()
