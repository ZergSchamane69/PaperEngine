#include "manager/scene_readout.hpp"
#include <iostream>
#include <stdexcept>

using namespace paper::manager;

namespace {
void checkGalacticReadout() {
    namespace galaxy = paper::galactic;
    const auto andromeda = galacticReadout(galaxy::andromeda, 18.19);
    const auto& [distance, detail, reference, camera] = andromeda.metrics;
    if (andromeda.name != "Andromeda (M31)" || andromeda.kind != "Spiralgalaxie" ||
        distance.label != L"Abstand zur Sonne" || distance.value != L"≈ 770.0 kpc" ||
        detail.label != L"Durchmesser" || detail.value != L"≈ 47 kpc" ||
        reference.label != L"Region" || reference.value != L"Lokale Gruppe" ||
        camera.label != L"Kameraabstand" || camera.value != L"50.19 kpc" ||
        andromeda.position != L"Kataloganker und Strukturmodell\r\nSpiralarme und Staub rekonstruiert." ||
        andromeda.source != L"NASA · McConnachie · Strukturmodell")
        throw std::runtime_error("Andromeda panel changed");

    const auto inside = galacticReadout(galaxy::inside, 15.2);
    if (inside.metrics[1].label != L"Spektralklasse" || !inside.metrics[1].value.empty())
        throw std::runtime_error("Empty spectrum must clear the previous diameter");
    const auto nearby = galacticReadout(galaxy::neighborhood, 14.425);
    if (nearby.name != "Sternumgebung" || nearby.metrics[1].value != L"≈ 8 pc")
        throw std::runtime_error("Local name or parsec diameter changed");

    const auto star = galacticReadout(galaxy::proxima, 7.65);
    if (star.metrics[1].value != L"M5.5 Ve" || star.metrics[2].label != L"Referenzepoche" ||
        star.metrics[2].value != L"J2017.5" || star.metrics[3].value != L"0.30 AE")
        throw std::runtime_error("Catalog star details changed");
    const auto orion = galacticReadout(galaxy::orion, 14.74);
    if (orion.metrics[0].value != L"≈ 414 pc" || orion.metrics[1].value != L"Prozedural" ||
        orion.source != L"Menten et al. (2007) · VLBA")
        throw std::runtime_error("Orion should show its rounded reference distance");
    const auto model = galacticReadout(galaxy::giant, 5.23);
    if (model.metrics[2].value != L"Andromeda" || model.source != L"PaperEngine · Nicht beobachtet")
        throw std::runtime_error("Model world must remain marked as hypothetical");
}

void checkCameraUnits() {
    using namespace paper::galactic;
    if (cameraDistanceText(auKm * .01 - 1) != L"1495978 km" ||
        cameraDistanceText(auKm * .01) != L"0.01 AE" ||
        cameraDistanceText(parsecKm * .01 - 1) != L"2062.65 AE" ||
        cameraDistanceText(parsecKm * .01) != L"0.01 pc" ||
        cameraDistanceText(parsecKm * 999.99) != L"999.99 pc" ||
        cameraDistanceText(parsecKm * 1000.) != L"1.00 kpc")
        throw std::runtime_error("Camera distance unit thresholds changed");
}
}

int main() try {
    checkGalacticReadout();
    checkCameraUnits();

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
