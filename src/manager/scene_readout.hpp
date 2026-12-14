#pragma once
#include "explorer/astronomical_time.hpp"
#include "explorer/galactic.hpp"
#include "explorer/local_sky.hpp"
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <string>
#include <string_view>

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

struct GalacticReadout {
    struct Metric {
        std::wstring_view label;
        std::wstring value;
    };

    std::string_view name, kind;
    std::array<Metric, 4> metrics;
    std::wstring_view position, source;
};

inline std::wstring cameraDistanceText(double km) {
    const double pc = km / galactic::parsecKm;
    if (pc >= 1000.) return std::format(L"{:.2f} kpc", pc / 1000.);
    if (pc >= .01) return std::format(L"{:.2f} pc", pc);
    if (km >= galactic::auKm * .01) return std::format(L"{:.2f} AE", km / galactic::auKm);
    return std::format(L"{:.0f} km", km);
}

inline GalacticReadout galacticReadout(int id, double logDistance) {
    const auto& object = galactic::object(id);
    GalacticReadout info{};
    info.name = id == galactic::neighborhood ? "Sternumgebung" : object.name;
    info.kind = object.kind;

    const double pc = object.centerPc.length();
    auto& [distance, detail, reference, camera] = info.metrics;
    distance.label = L"Abstand zur Sonne";
    if (pc >= 1000.) distance.value = std::format(L"≈ {:.1f} kpc", pc / 1000.);
    else if (id == galactic::orion) distance.value = L"≈ 414 pc";
    else distance.value = std::format(L"{:.2f} pc", pc);

    const bool model = galactic::modelTarget(id);
    if (model || galactic::regionTarget(id)) {
        detail = {L"Darstellung", L"Prozedural"};
    } else if (object.radiusPc) {
        const double diameter = 2 * object.radiusPc;
        detail = {L"Durchmesser", object.radiusPc > 1000.
            ? std::format(L"≈ {:.0f} kpc", diameter / 1000.)
            : std::format(L"≈ {:.0f} pc", diameter)};
    } else {
        detail = {L"Spektralklasse", std::wstring(object.spectrum)};
    }

    if (object.referenceEpoch) {
        reference = {L"Referenzepoche", std::format(L"J{:g}", object.referenceEpoch)};
    } else {
        reference.label = L"Region";
        if (id == galactic::m31System || id == galactic::giant) reference.value = L"Andromeda";
        else if (id >= galactic::proxima || id <= galactic::inside) reference.value = L"Milchstraße";
        else reference.value = L"Lokale Gruppe";
    }
    camera = {L"Kameraabstand", cameraDistanceText(std::pow(10., logDistance))};

    if (model) {
        info.position = L"Hypothetische Darstellung\r\nModellposition und Erscheinungsbild.";
        info.source = L"PaperEngine · Nicht beobachtet";
    } else {
        if (object.referenceEpoch) info.position = L"Karte · J2019.5\r\nKatalogastrometrie · ICRS";
        else if (id == galactic::orion) info.position = L"Distanz aus VLBA-Parallaxen\r\nGas und Staub stilisiert.";
        else if (id == galactic::galacticCenter) info.position = L"Richtung zu Sagittarius A*\r\nSternlicht und Staub modelliert.";
        else info.position = L"Kataloganker und Strukturmodell\r\nSpiralarme und Staub rekonstruiert.";
        info.source = id >= galactic::proxima ? object.source : L"NASA · McConnachie · Strukturmodell";
    }
    return info;
}
}
