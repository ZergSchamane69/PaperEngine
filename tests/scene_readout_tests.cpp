#include "manager/scene_readout.hpp"
#include <iostream>
#include <stdexcept>

using namespace paper::manager;

int main() try {
    if (sceneTimestamp({1959, 2, 1, 3, 4, 5.99}) != L"1959-02-01  03:04:05  TT" ||
        sceneTimestamp({1960, 1, 1}) != L"1960-01-01  00:00:00  UTC" ||
        sceneTimestamp({2016, 12, 31, 23, 59, 60}) != L"2016-12-31  23:59:60  UTC")
        throw std::runtime_error("Time scale, padding or truncation changed");

    constexpr auto quarterTurn = std::numbers::pi / 2;
    const auto below = horizonReadout({quarterTurn, -quarterTurn / 2}, false);
    if (below.altitude != L"-45.000°" || below.azimuth != L"90.000°" ||
        below.position != L"Unter dem Horizont\r\nGeometrischer Horizont\r\n0° Nord · 90° Ost")
        throw std::runtime_error("Horizon units or orientation changed");
    const auto edge = horizonReadout({}, false);
    if (edge.altitude != L"+0.000°" || !edge.position.starts_with(L"Über dem Horizont"))
        throw std::runtime_error("Zero altitude changed");
    const auto earth = horizonReadout({}, true);
    if (earth.altitude != L"—" || earth.azimuth != L"—" || !earth.position.starts_with(L"Beobachter auf der Erde"))
        throw std::runtime_error("Observer should have no direction");
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
