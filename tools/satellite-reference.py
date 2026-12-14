"""Reproduce the ISS reference independently with python-sgp4, Astropy and an IERS finals2000A file."""
import csv
import math
from pathlib import Path
import sys

from astropy import units as u
from astropy.coordinates import CartesianRepresentation, GCRS, ITRS, TEME
from astropy.time import Time
from astropy.utils import iers
from sgp4 import omm
from sgp4.api import Satrec

iers.conf.auto_download = False
row = next(csv.DictReader((Path(__file__).resolve().parents[1] / "tests/fixtures/satellite-iss.csv").open()))
satellite = Satrec()
omm.initialize(satellite, row)
t = Time(row["EPOCH"], scale="utc") + 30 * u.minute
with iers.earth_orientation_table.set(iers.IERS_A.open(sys.argv[1])):
    code, r, v = satellite.sgp4(t.jd1, t.jd2)
    if code:
        raise ValueError(code)
    teme = TEME(CartesianRepresentation(r * u.km), obstime=t)
    fixed = teme.transform_to(ITRS(obstime=t))
    loc = fixed.earth_location.geodetic
    x, y, z = teme.transform_to(GCRS(obstime=t)).cartesian.xyz.to_value(u.km)
    eps = math.radians(84381.448 / 3600)
    print("TEME km, km/s", r, v)
    print("Scene km", x, z * math.cos(eps) - y * math.sin(eps), y * math.cos(eps) + z * math.sin(eps))
    print("WGS84 deg N, deg E, km", loc.lat.degree, loc.lon.degree, loc.height.to_value(u.km))
