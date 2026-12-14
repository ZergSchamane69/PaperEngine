#pragma once
#include <array>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace paper {
enum class SourceType { wave, torus, clip, geometry, diagnosticMap, starfield, particleFlow, vortex, planet, solarExplorer };

struct GeneratorParams {
    double amplitude = 1, wavelength = 1, thickness = 1;
    int spacing = 23;
    double rotationX = .75, rotationY = .43, majorRadius = 3, tubeRadius = 1, zoom = 1;
    double lightAzimuth = 0, lightElevation = 0, brightness = 1;
    std::wstring ramp;
    std::array<int,2> origin{}, size{160,90};
    int count = 512, seed = 42, trails = 4, direction = 0;
    double depth = 4, perspective = 1, turbulence = 1, flowStrength = 1, lifetime = 4;
    double radius = .40, rotation = .55, distortion = .5, ringDensity = 1;
    double vortexTurbulence = .8, lensingStrength = 1;
    bool showTrails = true;
    double cameraDistance = 3.8, cameraFov = 48, orbitSpeed = .012, framingX = .49, ambient = .06;
    double surfaceDetail = .70, atmosphere = .12;
    bool earthSurface = false;
    double earthLongitude = 12;
    int focusBody = 3;
    double logDistance = 4.44269, yaw = 0, pitch = 18, cameraSpeed = 1;
    double epochDay = 0, daysPerSecond = .0045;
    bool realTime = false;
    double clockReference = 0;
    bool orbitLines = true, bodyLabels = true;
    bool eclipseTrack = false;
    int planetObservation{};
    int siteView{}; // 0: global, 1: centred on the site, 2: local horizon.
    int galacticTarget{};
    int satelliteGroup{}, focusSatellite{}, satelliteRevision{};
    bool satelliteOrbit=true;
    bool nightLights = true;
    double nightLightIntensity = 1, twilightDegrees = 10, cloudOcclusion = .75;
    bool operator==(const GeneratorParams&) const = default;
};
using ParamMember = std::variant<double GeneratorParams::*, int GeneratorParams::*,
    bool GeneratorParams::*, std::wstring GeneratorParams::*, std::array<int,2> GeneratorParams::*>;
struct ParamField {
    std::wstring_view id, label;
    ParamMember member;
    double minimum{}, maximum{}, step{};
    std::span<const std::wstring_view> choices{};
    bool legacy{};
};
struct GeneratorDesc {
    SourceType type;
    std::wstring_view id, wallpaper, title, description;
    std::span<const ParamField> fields;
    GeneratorParams defaults;
    int version = 1;
};
std::span<const GeneratorDesc> generators();
const GeneratorDesc* generator(SourceType);
const GeneratorDesc* generator(std::wstring_view id);
const GeneratorDesc& clipParameters();
void validateNumber(const ParamField&, double);
void validateRamp(const ParamField&, std::wstring_view);
void validateParameters(const GeneratorDesc&, const GeneratorParams&);
}
