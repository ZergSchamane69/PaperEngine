#pragma once
#include <array>
#include <cmath>
#include <string_view>
#include <cstdint>

namespace paper::solar {
struct Vec {
    double x{}, y{}, z{};
    Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vec operator*(double s) const { return {x*s,y*s,z*s}; }
    double dot(Vec b) const { return x*b.x+y*b.y+z*b.z; }
    double length() const { return std::sqrt(dot(*this)); }
};
enum Body { sun, mercury, venus, earth, moon, mars, jupiter, saturn, uranus, neptune, count };
struct BodyData {
    std::string_view label;
    Body parent;
    double radiusKm, axisKm, eccentricity, inclination, longitude, perihelion, node, periodDays;
    uint32_t color;
};
const BodyData& body(int id);
Vec orbitPoint(int id,double eccentricAnomaly);
using Positions = std::array<Vec,count>;
Positions keplerPositions(double daysFromJ2000);
Positions positions(double daysFromJ2000);
double closeZoom(int id); // log10 of camera distance in km
inline constexpr double systemZoom = 10.14;
}
