#pragma once
#include "solar_system.hpp"
#include <optional>

namespace paper::astro {
struct EclipseMaximum {
    double tdbDay;
    solar::Vec sun, moon; // Apparent geocentric GCRS-aligned vectors, km.
    solar::Vec axis, closest; // Unit vector sunward, offset from geocentre in km.
};
// Apparent geometry at one instant, with the same JPL and light-time model as the search.
EclipseMaximum apparentEclipseAt(double tdbDay);
// Apparent geocentric GCRS-aligned position, km, for an observed solar-system body.
solar::Vec apparentFromEarth(int body,double tdbDay);
// The date search minimizes axis distance before any terrestrial transformation.
// A missing bracket yields no result. Ephemeris gaps are reported as errors.
std::optional<EclipseMaximum> greatestEclipse(double startTdb,double endTdb,
    double scanSeconds=60.,double toleranceSeconds=.005);

struct EarthOrientationSample {
    int utcMjd;
    double xpArcsec, ypArcsec, ut1MinusUtcSeconds, dXArcsec, dYArcsec;
};
struct EarthOrientation {
    double ttDay, ut1Day; // Days relative to J2000, in the respective scales.
    double xp, yp, dX, dY; // Radians.
};
std::optional<EarthOrientation> interpolateEarthOrientation(double tdbDay,
    const EarthOrientationSample& first,const EarthOrientationSample& second);
using Rotation = std::array<solar::Vec,3>;
Rotation celestialToTerrestrial(const EarthOrientation&);
struct GeographicPoint { double latitude, longitude; }; // Radians, east positive.
struct EclipseSite {
    GeographicPoint location;
    double visibleSolarFraction;
    // Normal to the axis at the intercept. A negative umbra radius indicates antumbra.
    double umbraRadiusKm, penumbraRadiusKm;
};
std::optional<EclipseSite> eclipseSite(const EclipseMaximum&,const EarthOrientation&);

class EclipseIllumination {
public:
    static constexpr double equatorialRadiusKm=6378.137;
    EclipseIllumination(const EclipseMaximum&,const EarthOrientation&);
    // ITRS axes. The unit normal uses the texture's geodetic latitude and east longitude.
    double visibleFraction(solar::Vec normal) const;
private:
    solar::Vec sun_,moon_;
};
}

