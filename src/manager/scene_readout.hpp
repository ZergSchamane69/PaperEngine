#pragma once
#include "explorer/astronomical_time.hpp"
#include "explorer/local_sky.hpp"
#include <format>
#include <numbers>
#include <string>

namespace paper::manager {
inline std::wstring sceneTimestamp(astro::Civil time) {
    return std::format(L"{:04}-{:02}-{:02}  {:02}:{:02}:{:02}  {}",
        time.year, time.month, time.day, time.hour, time.minute, int(time.second),
        time.year < 1960 ? L"TT" : L"UTC");
}

struct HorizonReadout {
    std::wstring altitude;
    std::wstring azimuth;
    std::wstring position;
};

inline HorizonReadout horizonReadout(astro::Horizontal direction, bool observer) {
    constexpr double degrees = 180. / std::numbers::pi;
    const auto location = observer ? L"Beobachter auf der Erde" :
        direction.altitude < 0. ? L"Unter dem Horizont" : L"Über dem Horizont";
    return {
        observer ? L"—" : std::format(L"{:+.3f}°", direction.altitude * degrees),
        observer ? L"—" : std::format(L"{:.3f}°", direction.azimuth * degrees),
        std::wstring(location) + L"\r\nGeometrischer Horizont\r\n0° Nord · 90° Ost"
    };
}
}
