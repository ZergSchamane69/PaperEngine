#pragma once
#include "solar_system.hpp"
#include <filesystem>

namespace paper::solar {
// Geometric body centres, ecliptic J2000, scene axes (X,Z,Y), km and km/s.
struct State { Vec position, velocity; };
enum class OrbitSource { horizons, outsideTable, missingTable, invalidTable };
struct SystemFrame {
    Positions position{}, velocity{};
    State sunFromSSB{};
    OrbitSource source{};
};
inline constexpr double firstJplDay=-10227.5, lastJplDay=18627.5;
SystemFrame statesAt(double tdbDay);
OrbitSource orbitSource(double tdbDay);
OrbitSource inspectTable(const std::filesystem::path& path);
}

