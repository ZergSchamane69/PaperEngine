#pragma once
#include "eclipse_science.hpp"

namespace paper::astro {
struct ObserverSite {
    double latitude{}, longitude{}; // WGS84 degrees, east positive, at sea level.
    bool operator==(const ObserverSite&) const = default;
};
bool validSite(ObserverSite);

struct Horizontal {
    double azimuth{}, altitude{}; // Radians, north through east. Geometric altitude.
};
using LocalSky = std::array<Horizontal,solar::count>;
struct HorizonAxes {
    solar::Vec east,north,zenith; // Ecliptic J2000, Y up, in Explorer axes.
    Horizontal horizontal(solar::Vec direction) const;
};
HorizonAxes horizonAxes(ObserverSite,double tdbDay);
LocalSky localSky(ObserverSite,double tdbDay);
bool localSkyUsesJpl(double tdbDay);
}
