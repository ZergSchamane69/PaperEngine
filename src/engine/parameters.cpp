#include "parameters.hpp"
#include "explorer/galactic.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace paper {
namespace {
using P = GeneratorParams;
constexpr ParamField ramp{L"ramp",L"Zeichenfolge",&P::ramp,2,95};
constexpr ParamField origin{L"originCell",L"Zellursprung X, Y",&P::origin,INT32_MIN,INT32_MAX,0,{},true};
constexpr ParamField brightness{L"brightness",L"Helligkeit",&P::brightness,0,3,.05};
constexpr ParamField seed{L"seed",L"Seed",&P::seed,0,INT32_MAX};
constexpr std::wstring_view directions[]{L"Vorwärts",L"Rückwärts",L"Nach rechts",L"Nach links"};
constexpr ParamField waveFields[]{
    {L"amplitudeScale",L"Amplitude",&P::amplitude,0,16,.05},
    {L"wavelengthScale",L"Wellenlänge",&P::wavelength,.125,16,.125},
    {L"thicknessScale",L"Banddicke",&P::thickness,.125,8,.125},
    {L"spacingRows",L"Bandabstand (Zellen)",&P::spacing,1,200,1},
    {L"ramp",L"Zeichenfolge",&P::ramp,10,10,0,{},true},
};
constexpr ParamField torusFields[]{
    {L"rotationX",L"Rotation X (rad/s)",&P::rotationX,-4,4,.05},
    {L"rotationY",L"Rotation Y (rad/s)",&P::rotationY,-4,4,.05},
    {L"majorRadius",L"Hauptradius",&P::majorRadius,.25,6,.05},
    {L"tubeRadius",L"Rohrradius",&P::tubeRadius,.05,4,.05},
    {L"zoom",L"Zoom",&P::zoom,.2,3,.05},
    {L"lightAzimuth",L"Licht horizontal (°)",&P::lightAzimuth,-180,180,1},
    {L"lightElevation",L"Licht vertikal (°)",&P::lightElevation,-90,90,1},
    brightness, ramp, origin,
    {L"sizeCells",L"Rasterbreite, Rasterhöhe",&P::size,1,INT32_MAX,0,{},true},
};
constexpr ParamField starFields[]{
    {L"count",L"Sternzahl",&P::count,1,8192,1},
    {L"depth",L"Tiefe",&P::depth,1.25,12,.25},
    {L"perspective",L"Perspektive",&P::perspective,.25,3,.05},
    {L"direction",L"Flugrichtung",&P::direction,0,3,1,directions},
    brightness, ramp, seed,
};
constexpr ParamField flowFields[]{
    {L"count",L"Partikelzahl",&P::count,1,2048,1},
    {L"turbulence",L"Turbulenz",&P::turbulence,0,3,.05},
    {L"flowStrength",L"Strömungsstärke",&P::flowStrength,0,3,.05},
    {L"lifetime",L"Lebensdauer (s)",&P::lifetime,.5,12,.25},
    {L"showTrails",L"Spuren anzeigen",&P::showTrails,0,1},
    {L"trails",L"Spurpunkte",&P::trails,0,12,1},
    brightness, ramp, seed,
};
constexpr ParamField vortexFields[]{
    {L"radius",L"Radius",&P::radius,.08,.65,.01},
    {L"rotation",L"Rotation (rad/s)",&P::rotation,-4,4,.05},
    {L"distortion",L"Verzerrung",&P::distortion,0,2,.05},
    {L"ringDensity",L"Ringdichte",&P::ringDensity,.25,2,.05},
    {L"turbulence",L"Turbulenz",&P::vortexTurbulence,0,2,.05},
    {L"lensingStrength",L"Linsenstärke",&P::lensingStrength,0,2,.05},
    brightness, ramp,
};
constexpr ParamField planetFields[]{
    {L"rotation",L"Planetenrotation (rad/s)",&P::rotation,-.4,.4,.005},
    {L"cameraDistance",L"Kameraabstand (Radien)",&P::cameraDistance,2.4,6,.05},
    {L"cameraFov",L"Vertikaler Bildwinkel (°)",&P::cameraFov,36,66,1},
    {L"orbitSpeed",L"Kameraorbit (rad/s)",&P::orbitSpeed,-.08,.08,.002},
    {L"framingX",L"Bildschwerpunkt X",&P::framingX,.10,.90,.005},
    {L"lightAzimuth",L"Licht horizontal (°)",&P::lightAzimuth,-180,180,1},
    {L"lightElevation",L"Licht vertikal (°)",&P::lightElevation,-90,90,1},
    {L"ambient",L"Restlicht",&P::ambient,0,.30,.01},
    {L"surfaceDetail",L"Oberflächendetails",&P::surfaceDetail,0,1,.05},
    {L"atmosphere",L"Atmosphäre",&P::atmosphere,0,.4,.01},
    {L"earthSurface",L"Erde in natürlichen Farben",&P::earthSurface,0,1},
    {L"earthLongitude",L"Erdlängengrad zu Beginn (°)",&P::earthLongitude,-180,180,1},
    {L"starCount",L"Sternzahl",&P::count,0,2048,1},
    brightness, ramp, seed,
};
constexpr std::wstring_view bodies[]{L"Sonne",L"Merkur",L"Venus",L"Erde",L"Mond",L"Mars",L"Jupiter",L"Saturn",L"Uranus",L"Neptun"};
constexpr std::wstring_view satelliteGroups[]{L"Aus",L"Nur ISS",L"Raumstationen",L"GPS und Galileo",L"Starlink-Auswahl",L"Alle geladenen"};
constexpr ParamField solarFields[]{
    {L"focusBody",L"Fokusobjekt",&P::focusBody,0,9,1,bodies},
    {L"logDistance",L"Abstand (log10 km)",&P::logDistance,3.45,20.6,.01},
    {L"yaw",L"Ansicht horizontal (°)",&P::yaw,-180,180,1},
    {L"pitch",L"Ansicht vertikal (°)",&P::pitch,-85,85,1},
    {L"cameraSpeed",L"Kamerageschwindigkeit",&P::cameraSpeed,.25,4,.05},
    {L"daysPerSecond",L"Simulationstage pro Sekunde",&P::daysPerSecond,-30,30,.001},
    {L"epochDay",L"Simulationstag ab J2000",&P::epochDay,-36525,36525,1},
    {L"orbitLines",L"Umlaufbahnen",&P::orbitLines,0,1},
    {L"bodyLabels",L"Beschriftungen",&P::bodyLabels,0,1},
    {L"nightLights",L"Stadtlichter der Erde",&P::nightLights,0,1},
    {L"nightLightIntensity",L"Helligkeit der Stadtlichter",&P::nightLightIntensity,0,2,.05},
    {L"twilightDegrees",L"Dämmerung unter dem Horizont (°)",&P::twilightDegrees,2,24,.5},
    {L"cloudOcclusion",L"Abschattung der Lichter durch Wolken",&P::cloudOcclusion,0,1,.05},
    {L"atmosphere",L"Erdatmosphäre",&P::atmosphere,0,.4,.01},
    {L"realTime",L"Aktuelle UTC-Systemzeit",&P::realTime,0,1},
    {L"satelliteGroup",L"Satellitengruppe",&P::satelliteGroup,0,5,1,satelliteGroups},
    {L"satelliteOrbit",L"Satellitenbahn",&P::satelliteOrbit,0,1},
    {L"galacticTarget",L"Galaktisches Ziel",&P::galacticTarget,0,galactic::count-1,1},
    {L"focusSatellite",L"Satellitenfokus (NORAD)",&P::focusSatellite,0,999999999,1},
    {L"satelliteRevision",L"Katalogstand",&P::satelliteRevision,0,2147483647,1},
    {L"clockReference",L"Zeitanker (TDB)",&P::clockReference,-36525,36525},
    {L"eclipseTrack",L"Bahn der Schattenmitte",&P::eclipseTrack,0,1},
    {L"planetObservation",L"Beobachtung von der Erde",&P::planetObservation,0,2,1},
    {L"siteView",L"Standortansicht",&P::siteView,0,2,1}
};
constexpr ParamField clipFields[]{origin};
const GeneratorDesc catalog[]{
    {SourceType::wave,L"wave",L"builtin.wave",L"Welle",L"ASCII-Welle mit gemeinsamer Weltzeit.",waveFields,
        GeneratorParams{.ramp=L" .:-=+*#%@"}},
    {SourceType::torus,L"torus",L"builtin.torus",L"Torus",L"Dreidimensionaler ASCII-Torus.",torusFields,
        GeneratorParams{.ramp=L" .,:;irsXA253hMHGS#9B&@"}},
    {SourceType::starfield,L"starfield",L"builtin.starfield",L"Starfield",L"Perspektivisches Sternenfeld.",starFields,
        GeneratorParams{.ramp=L" .:+*@"}},
    {SourceType::particleFlow,L"particle_flow",L"builtin.particle_flow",L"Particle Flow",L"Lichtspuren in einem Strömungsfeld.",flowFields,
        GeneratorParams{.ramp=L" .:-=+*#",.count=256}},
    {SourceType::vortex,L"vortex",L"builtin.vortex",L"Vortex",L"Schwarzes Loch mit turbulenter Akkretion und gebogenem Licht.",vortexFields,
        GeneratorParams{.ramp=L" .,:;~-=+*x%#@"}},
    {SourceType::solarExplorer,L"solar_explorer",L"builtin.solar_explorer",L"Cosmic Explorer",
        L"Mausrad zum Zoomen, ziehen zum Drehen, Doppelklick zum Fokussieren.",solarFields,
        GeneratorParams{.ramp=L" .:-=+*#%@"}},
    {SourceType::planet,L"planet",L"builtin.planet",L"Planet",L"Perspektivischer ASCII-Planet im Sternenfeld.",planetFields,
        GeneratorParams{.lightAzimuth=-56,.lightElevation=18,.ramp=L" .:-=+*#%@",.count=1024,.rotation=.065}},
};
}

std::span<const GeneratorDesc> generators() { return catalog; }
const GeneratorDesc* generator(SourceType type) {
    for (const auto& desc : generators()) if (desc.type==type) return &desc;
    return nullptr;
}
const GeneratorDesc* generator(std::wstring_view id) {
    for (const auto& desc : generators()) if (desc.id==id || desc.wallpaper==id) return &desc;
    return nullptr;
}
const GeneratorDesc& clipParameters() {
    static const GeneratorDesc desc{SourceType::clip,L"clip",{},L"ASCII-Clip",{},clipFields,{}};
    return desc;
}
void validateNumber(const ParamField& field,double value) {
    if (!std::isfinite(value) || value < field.minimum || value > field.maximum) {
        std::string name;
        for (const auto ch : field.id) name.push_back(static_cast<char>(ch));
        throw std::invalid_argument("parameter outside supported range: " + name);
    }
}
void validateRamp(const ParamField& field,std::wstring_view value) {
    validateNumber(field,double(value.size()));
    if (value.front()!=L' ' || (!field.legacy && value.find_first_not_of(L' ')==value.npos) ||
        std::ranges::any_of(value,[](wchar_t ch) { return ch<L' ' || ch>L'~'; }))
        throw std::invalid_argument("ASCII ramp must start with space and contain a visible printable glyph");
}
void validateParameters(const GeneratorDesc& desc,const GeneratorParams& p) {
    for (const auto& field : desc.fields) {
        std::visit([&](auto member) {
            using Value = std::remove_cvref_t<decltype(p.*member)>;
            if constexpr (std::is_same_v<Value,std::wstring>) validateRamp(field,p.*member);
            else if constexpr (std::is_same_v<Value,std::array<int,2>>) {
                for (auto coordinate : p.*member) validateNumber(field,coordinate);
            } else validateNumber(field,p.*member);
        },field.member);
    }
    if (desc.type==SourceType::torus && p.tubeRadius>=p.majorRadius)
        throw std::invalid_argument("tubeRadius must be smaller than majorRadius");
}
}
