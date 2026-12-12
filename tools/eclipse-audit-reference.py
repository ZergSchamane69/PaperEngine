"""Reproduce the eclipse sensitivity audit with independent ERFA and DE440s.
Optional analysis dependencies: numpy, pyerfa, jplephem, geographiclib.
No network access. The inputs are local NASA/NAIF and IERS files.
"""

import argparse
import math
import struct
from functools import lru_cache
from pathlib import Path

import erfa
import numpy as np
from geographiclib.geodesic import Geodesic
from jplephem.spk import SPK

rad = np.pi / 180
as2r = rad / 3600
c = 299792.458
R = 6371.0
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("de440s", type=Path)
parser.add_argument("c04", type=Path)
args = parser.parse_args()
raw = Path("data/horizons-v1.bin").read_bytes()
off = 8
tracks = {}
for i in range(10):
    target, origin, first, step, n = struct.unpack_from("<iiddI", raw, off)
    off += 28
    tracks[target] = (first, step, np.frombuffer(raw, "<d", n * 6, off).reshape(n, 6))
    off += 48 * n
vals = {}
for l in args.c04.read_text().splitlines():
    if not l.startswith("#") and l.strip():
        row = l.split()
        vals[int(float(row[4]))] = np.array(row[5:10], float)
eps = 84381.448 * as2r
E = np.array([[1, 0, 0], [0, np.cos(eps), -np.sin(eps)], [0, np.sin(eps), np.cos(eps)]])
spk = SPK.open(args.de440s)


def evalTrack(id, t):
    first, step, knots = tracks[id]
    index = (t - first) / step
    i = int(index)
    u = index - i
    a, va = knots[i, :3], knots[i, 3:]
    b, vb = knots[i + 1, :3], knots[i + 1, 3:]
    dt = step * 86400
    dd = b - a
    C = 3 * dd - dt * (2 * va + vb)
    D = -2 * dd + dt * (va + vb)
    return E @ (a + (va * dt + (C + D * u) * u) * u), E @ (
        va + (2 * C + 3 * D * u) * u / dt
    )


@lru_cache(maxsize=256)
def de440_knot(target, day):
    point, velocity = state(target, day, "spk")
    parent = {10: None, 399: 10, 301: 399}[target]
    if parent is not None:
        origin, origin_velocity = state(parent, day, "spk")
        point, velocity = point - origin, velocity - origin_velocity
    return point, velocity


def sparse_de440(target, time):
    first, step, _ = tracks[target]
    left = first + math.floor((time - first) / step) * step
    fraction = (time - left) / step
    start, va = de440_knot(target, left)
    end, vb = de440_knot(target, left + step)
    seconds = step * 86400
    delta = end - start
    c = 3 * delta - seconds * (2 * va + vb)
    d = -2 * delta + seconds * (va + vb)
    return (
        start + (va * seconds + (c + d * fraction) * fraction) * fraction,
        va + (2 * c + 3 * d * fraction) * fraction / seconds,
    )


def state(id, t, model):
    if model == "spk":
        de, evel = spk[0, 3].compute_and_differentiate(2451545.0, t)
        if id == 10:
            p, v = spk[0, 10].compute_and_differentiate(2451545.0, t)
        else:
            p, v = spk[3, id].compute_and_differentiate(2451545.0, t)
            p = p + de
            v = v + evel
        return p, v / 86400
    evaluate = sparse_de440 if model == "spk-sampled" else evalTrack
    s, sv = evaluate(10, t)
    if id == 10:
        return s, sv
    e, ev = evaluate(399, t)
    if id == 399:
        return s + e, sv + ev
    m, mv = evaluate(301, t)
    return s + e + m, sv + ev + mv


def vectors(t, mode, model):
    o, v = state(399, t, model)

    def body(id):
        r = state(id, t, model)[0] - o
        if mode in ["light", "app"]:
            for _ in range(3):
                r = state(id, t - np.linalg.norm(r) / (c * 86400), model)[0] - o
        if mode == "app":
            d = np.linalg.norm(r)
            r = (
                erfa.ab(
                    r / d,
                    v / c,
                    np.linalg.norm(state(10, t, model)[0] - o) / 149597870.7,
                    np.sqrt(1 - v @ v / c**2),
                )
                * d
            )
        return r

    return body(10), body(301)


def axis(t, mode, model):
    S, M = vectors(t, mode, model)
    d = S if mode == "parallel" else S - M
    d = d / np.linalg.norm(d)
    p = M - d * (M @ d)
    return p, d


def max_time(start, mode, model, step=60, tol=0.001):
    def metric(s):
        p, _ = axis(start + s / 86400, mode, model)
        return p @ p

    best = min(range(0, 86400, step), key=metric)
    a, b = best - step, best + step
    while b - a > tol:
        mid = (a + b) / 2
        if metric(mid + 2) > metric(mid - 2):
            b = mid
        else:
            a = mid
    return (a + b) / 2


def site(t, p, d, mode, shape, tt_minus_utc):
    g = 6.239996 + 1.99096871e-7 * t * 86400
    tt = t - 0.001657 * np.sin(g + 0.01671 * np.sin(g)) / 86400
    utc = tt - tt_minus_utc / 86400
    mjd = utc + 51544.5
    f = mjd - int(mjd)
    xp, yp, dut, dx, dy = vals[int(mjd)] * (1 - f) + vals[int(mjd) + 1] * f
    theta = (280.46061837 + 360.98564736629 * utc) * rad
    R3 = erfa.rz(theta, np.eye(3))
    if mode == "dut":
        R3 = erfa.rz(theta + 360.98564736629 * rad * dut / 86400, np.eye(3))
    if mode in ["iau", "iers"]:
        X, Y, s = erfa.xys06a(2451545.0, tt)
        if mode == "iers":
            X += dx * as2r
            Y += dy * as2r
        R3 = erfa.c2tcio(
            erfa.c2ixys(X, Y, s),
            erfa.era00(2451545.0, utc + (dut if mode == "iers" else 0) / 86400),
            erfa.pom00(
                xp * as2r if mode == "iers" else 0,
                yp * as2r if mode == "iers" else 0,
                erfa.sp00(2451545.0, tt),
            ),
        )
    p = R3 @ p
    d = R3 @ d
    s = (
        np.array([R] * 3)
        if shape == "sphere"
        else np.array([6378.137, 6378.137, 6356.752314245])
    )
    P = p / s
    D = d / s
    b = P @ D
    discr = b * b - (D @ D) * (P @ P - 1)
    q = (-b + np.sqrt(discr)) / (D @ D)
    point = p + q * d
    if shape == "sphere":
        ll = (
            np.array(
                [
                    np.arctan2(point[2], np.hypot(*point[:2])),
                    np.arctan2(point[1], point[0]),
                ]
            )
            / rad
        )
    else:
        ll = np.array(erfa.gc2gd(1, point * 1000))[[1, 0]] / rad
    return ll, dut


# Eclipse Predictions by Fred Espenak, NASA's GSFC.
# These TT timestamps and positions are only used after optimization.
events = [
    (2017, 8, 21, 18 * 3600 + 26 * 60 + 40.3, 36 + 58 / 60, -87 - 40.3 / 60),
    (2024, 4, 8, 18 * 3600 + 18 * 60 + 29, 25 + 17.2 / 60, -104 - 8.3 / 60),
    (2026, 8, 12, 17 * 3600 + 47 * 60 + 5.2, 65 + 13.5 / 60, -25 - 13.7 / 60),
]
for y, m, j, ref, lat, lon in events:
    jd, frac = erfa.cal2jd(y, m, j)
    tt_minus_utc = 32.184 + erfa.dat(y, m, j, 0)
    tt = (jd - 2451545.0) + frac + tt_minus_utc / 86400
    g = 6.239996 + 1.99096871e-7 * tt * 86400
    start = tt + 0.001657 * np.sin(g + 0.01671 * np.sin(g)) / 86400
    lastmode = None
    print(y)
    for mode, ori, shape, model in [
        ("parallel", "gmst", "sphere", "table"),
        ("geom", "gmst", "sphere", "table"),
        ("light", "gmst", "sphere", "table"),
        ("app", "gmst", "sphere", "table"),
        ("app", "dut", "sphere", "table"),
        ("app", "iau", "sphere", "table"),
        ("app", "iers", "sphere", "table"),
        ("app", "iers", "ellipsoid", "table"),
        ("app", "iers", "ellipsoid", "spk"),
        ("app", "iers", "ellipsoid", "spk-sampled"),
    ]:
        if (mode, model) != lastmode:
            t = max_time(start, mode, model)
            p, d = axis(start + t / 86400, mode, model)
            lastmode = (mode, model)
        ll, dut = site(start + t / 86400, p, d, ori, shape, tt_minus_utc)
        dist = Geodesic.WGS84.Inverse(*ll, lat, lon)["s12"] / 1000
        print(
            f"{mode:9} {ori:5} {shape:10} {model:5} utc={t:.4f} dt={t - (ref - tt_minus_utc):+.4f} "
            f"lat,lon= {ll[0]:.7f} {ll[1]:.7f} dist={dist:.5f} dut={dut:.7f}"
        )


spk.close()
