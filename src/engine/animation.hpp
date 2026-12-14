#pragma once
#include "clip.hpp"
#include "torus.hpp"
#include "procedural.hpp"
#include "planet.hpp"
#include "explorer/solar_explorer.hpp"
#include <array>
#include <variant>

namespace paper {
class PlaybackTime {
    MediaTime activeAnchor_{}, mediaAnchor_{};
    std::int64_t speed_ = 1000;
public:
    static constexpr std::int64_t maxSpeed = (std::int64_t{1} << 53)-1;
    MediaTime mediaAt(MediaTime active) const;
    MediaTime activeAtOrAfter(MediaTime media) const;
    void setSpeed(std::int64_t speed, MediaTime active);
    void restart(MediaTime active) { activeAnchor_ = active; mediaAnchor_ = {}; }
};
struct Continuous {};
struct Hold {};
struct At { MediaTime time; };
struct SampleInfo {
    std::uint64_t visualId{};
    std::variant<Continuous, At, Hold> next;
};
struct Wave {
    std::array<GlyphId,10> ramp{};
    double amplitude = 1, wavelength = 1, thickness = 1;
    int spacing = 23;
    MediaTime time{};
    Wave();
};
struct Clip {
    PreparedAsset asset;
    CellRect world;
    bool loop = true;
    size_t frame{};
    SampleInfo prepare(MediaTime);
    Tile readTile(const Grid&) const;
};
enum class GeometryMode { animated, diagnosticMap };
struct Geometry {
    GeometryMode mode = GeometryMode::animated;
    std::vector<CellRect> viewports;
    CellRect canvas{0,0,1,1};
    int markerX{}, markerY{};
    int diagonalTop{}, diagonalBottom{};
    bool sharedRow = true;
    MediaTime time{};
    void setLayout(std::vector<CellRect> areas);
    void sample(MediaTime);
    Tile tile(const Grid&, Scratch&) const;
};
using Source = std::variant<Wave, Torus, Clip, Geometry, Starfield, ParticleFlow, Vortex, Planet, SolarExplorer>;
struct ValidatedSpec {
    SourceType type = SourceType::wave;
    std::array<GlyphId,10> ramp = Wave{}.ramp;
    std::array<int,2> origin{};
    std::array<int,2> size{160,90};
    std::filesystem::path file;
    bool loop = true;
    GeneratorParams params;
    bool operator==(const ValidatedSpec&) const = default;
};
Source makeSource(const ValidatedSpec&, PreparedAsset);
SampleInfo prepare(Source&, MediaTime);
Tile readTile(const Source&, const Grid&, Scratch&);
bool canUpdateSource(const ValidatedSpec&,const ValidatedSpec&);
void updateSource(Source&,ValidatedSpec&,ValidatedSpec,MediaTime);
void setSourceWorld(Source&,WorldBox);
}
