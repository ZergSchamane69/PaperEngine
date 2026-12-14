#pragma once
#include "engine/universe.hpp"

namespace paper::earth {
// Equatorial basis used by the Earth material: +Y north, -Z at RA zero, +X east.
universe::Vector equatorial(universe::Vector ecliptic);
universe::Vector worldVector(universe::Vector equatorial);
double greenwichRadians(double daysFromJ2000);
double nightRadiance(double longitudeDeg, double latitudeDeg, double lod);
double nightFactor(double normalDotSun, double twilightSine);
inline constexpr int atlasWidth = 2048;
}
