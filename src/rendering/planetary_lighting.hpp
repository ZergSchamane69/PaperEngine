#pragma once
#include "explorer/solar_system.hpp"
#include <optional>

namespace paper::solar {
struct Orientation {
    Vec prime, north, east;
    Vec local(Vec v) const { return {v.dot(prime),v.dot(north),v.dot(east)}; }
};
Orientation orientation(int id,double day,const Positions&);
std::optional<double> rotationPeriodHours(int id);

struct Occluder { Vec center; double radius; };
struct Sunlight {
    Vec direction;
    double angularRadius{}, irradiance{}, exposure{};
    std::array<Occluder,count-2> occluders;
    size_t count{};
};
Sunlight sunlight(const Positions&,int receiver,double extent=1.);
double visibleSun(Vec direction,double angularRadius,Vec toOccluder,double radius);
double visibility(const Sunlight&,Vec localPoint);
double diffuse(double incidence,double twilightWidth);
}
