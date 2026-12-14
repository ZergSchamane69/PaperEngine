#pragma once
#include "engine/parameters.hpp"
#include <windows.h>
#include <optional>

namespace paper::manager {
struct SatelliteChoice {
    int group{}, norad{}, revision{};
    bool orbit{}, present{};
    std::optional<double> epoch;
};
std::optional<SatelliteChoice> chooseSatellite(HWND parent,const GeneratorParams&);
}
