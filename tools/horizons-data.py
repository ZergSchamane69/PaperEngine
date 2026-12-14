"""Build the offline geometric state table and disjoint Horizons check vectors.
Developer tool. Requires an operator contact for JPL fair use; no runtime network.
"""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import time
from urllib import error, parse, request

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / "build" / "horizons-cache"
FIRST = 2441317.5  # 1972-01-01 00 TDB
LAST = 2470172.5   # 2051-01-01 00 TDB
# target, origin, uniform knot spacing in days; Moon is geocentric.
TRACKS = [(10, 0, 4), (199, 10, 1), (299, 10, 2), (399, 10, 1),
          (301, 399, .5), (499, 10, 2), (599, 10, 2), (699, 10, 2),
          (799, 10, 4), (899, 10, 4)]
CHECK = [2451545., 2460409.262835, 2461376.687321, 2469999.123456, FIRST, LAST]


def query(target, origin, when, contact):
    args = dict(format="json", COMMAND=str(target), CENTER=f"500@{origin}",
                EPHEM_TYPE="VECTORS", VEC_TABLE="2", VEC_CORR="NONE", CSV_FORMAT="YES",
                OBJ_DATA="NO", OUT_UNITS="KM-S", REF_PLANE="ECLIPTIC", REF_SYSTEM="ICRF",
                TIME_TYPE="TDB", **when)
    url = "https://ssd.jpl.nasa.gov/api/horizons.api?" + parse.urlencode(args)
    path = CACHE / (hashlib.sha256(url.encode()).hexdigest() + ".json")
    if not path.exists():
        for attempt in range(4):
            try:
                req = request.Request(url, headers={"User-Agent": f"PaperEngine Horizons data builder ({contact})"})
                with request.urlopen(req, timeout=150) as response:
                    payload = response.read()
                result = json.loads(payload)
                if "$$EOE" not in result.get("result", ""):
                    raise ValueError(str(result)[:1400])
                path.write_bytes(payload)
                break
            except (TimeoutError, error.URLError) as exc:
                if attempt == 3 or (isinstance(exc, error.HTTPError) and 400 <= exc.code < 500 and exc.code != 429):
                    raise
                time.sleep(2 ** (attempt + 2))
    decoded = json.loads(path.read_bytes())
    if decoded["signature"]["version"] not in ("1.2", "1.3"):
        raise ValueError("Check Horizons API revision")
    result = decoded["result"]
    header, data = result.split("$$SOE")
    target_line = re.search(r"Target body name:\s*([^\n]+)", header)[1].strip()
    center_line = re.search(r"Center body name:\s*([^\n]+)", header)[1].strip()
    assert f"({target})" in target_line and f"({origin})" in center_line
    assert "GEOMETRIC cartesian states" in header and "Ecliptic of J2000.0" in header and "KM-S" in header
    rows = []
    for row in csv.reader(data.split("$$EOE")[0].strip().splitlines()):
        state = tuple(map(float, row[2:8]))
        assert len(state) == 6 and all(map(math.isfinite, state))
        rows.append((float(row[0]), state))
    return rows, target_line, center_line


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--contact", required=True, help="Operator contact URL or email in the User-Agent")
    args = parser.parse_args()
    CACHE.mkdir(parents=True, exist_ok=True)
    data = bytearray(b"PEJPL001")
    checks, metadata = [], []
    for target, origin, step in TRACKS:
        intervals = math.ceil((LAST - FIRST) / step)
        data += struct.pack("<iiddI", target, origin, FIRST-2451545, step, intervals+1)
        for start in range(0, intervals+1, 9000):
            end = min(start+8999, intervals)
            when = dict(START_TIME=f"'JD{FIRST+start*step}'", STOP_TIME=f"'JD{FIRST+end*step}'",
                        STEP_SIZE=f"'{int(step*24)} h'")
            if start == end:
                when = dict(TLIST=str(FIRST+start*step))
            rows, label, center = query(target, origin, when, args.contact)
            assert len(rows) == end-start+1
            for i, (jd, state) in enumerate(rows):
                assert jd == FIRST+(start+i)*step
                data += struct.pack("<6d", *state)
        metadata.append(dict(target=label, center=center, stepDays=step, samples=intervals+1))
        rows, _, _ = query(target, origin, dict(TLIST="'"+",".join(map(str, CHECK))+"'"), args.contact)
        assert sorted(j for j, _ in rows) == sorted(CHECK)
        for jd, state in rows:
            checks.append([target, origin, jd, *state])
        print(label, intervals+1, flush=True)
    (ROOT/"data").mkdir(exist_ok=True)
    (ROOT/"data"/"horizons-v1.bin").write_bytes(data)
    manifest = dict(firstJdTdb=FIRST, lastJdTdb=LAST, bytes=len(data),
                    sha256=hashlib.sha256(data).hexdigest(), tracks=metadata)
    (ROOT/"data"/"horizons-v1.json").write_text(json.dumps(manifest, indent=2)+"\n")
    with (ROOT/"tests"/"fixtures"/"horizons-vectors.csv").open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow("target center jdTDB x_km y_km z_km vx_kms vy_kms vz_kms".split())
        writer.writerows(checks)
    print(manifest["sha256"])


if __name__ == "__main__":
    main()

