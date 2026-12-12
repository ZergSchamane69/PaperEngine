#pragma once
#include "solar_system.hpp"
#include <span>

namespace paper::galactic {
using solar::Vec;
inline constexpr double auKm=149597870.7, lightYearKm=9460730472580.8;
inline constexpr double parsecKm=auKm*206264.80624709636;
inline constexpr double maxZoom=20.6;
enum Target { none, neighborhood, inside, milkyWay, localGroup, andromeda, triangulum,
              proxima, alphaCen, barnard, sirius, m31System, desert, ice, giant,
              alphaCenA, alphaCenB, orion, galacticCenter, count };
enum class Material { none, stellar, dryRock, ice, gas };
constexpr bool modelTarget(int target) { return target>=m31System && target<=giant; }
inline constexpr double neighborhoodEpoch=2019.5;
inline constexpr int firstPick=1100000000; // Beyond every supported NORAD pick ID.
constexpr bool isPick(int id) { return id>firstPick && id<firstPick+count; }
constexpr int pickId(int target) { return firstPick+target; }
struct Location {
    Vec pc{},km{};
    Vec relativeKm(const Location& origin) const { return (pc-origin.pc)*parsecKm+(km-origin.km); }
};
struct Object {
    std::string_view name, kind;
    Vec centerPc;
    double radiusPc, zoom, yaw, pitch;
    uint32_t color;
    Vec systemKm{};
    double radiusKm{};
    int parent{};
    Material material{};
    std::wstring_view spectrum{};
    std::wstring_view source{};
    double referenceEpoch{};
};
Vec equatorial(double raDegrees,double decDegrees);
inline constexpr double centerRa=266.405, centerDec=-28.936;
struct GalacticAxes { Vec outward, sideways, north; };
const GalacticAxes& milkyWayAxes();
constexpr bool regionTarget(int id) { return id==orion || id==galacticCenter; }
const Object& object(int target);
int starAlias(std::wstring_view text);
double minimumZoom(int target);
int navigationId(int planet,int group,int satellite,int target);
}
