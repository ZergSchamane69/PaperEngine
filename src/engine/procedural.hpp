#pragma once
#include "core.hpp"
#include "parameters.hpp"

namespace paper {
inline constexpr WorldBox previewWorld{{0,0},{960,540}};
bool usesWorldLayout(SourceType);
size_t proceduralBytes(SourceType,const GeneratorParams&);
double seededUnit(uint32_t seed,uint32_t id,uint32_t stream);

class AsciiRamp {
    std::array<GlyphId,glyphCount> glyphs_{};
    size_t count_{};
public:
    explicit AsciiRamp(std::wstring_view);
    GlyphId level(double intensity) const;
    GlyphId operator[](GlyphId level) const { return glyphs_[level]; }
};
class PointFrame {
    struct Stamp { int x,y; GlyphId level; };
    std::vector<Stamp> stamps_;
    AsciiRamp ramp_;
public:
    PointFrame(size_t capacity,std::wstring_view ramp);
    static size_t storage(size_t count) { return count*sizeof(Stamp); }
    void clear() { stamps_.clear(); }
    void ramp(std::wstring_view text) { ramp_ = AsciiRamp(text); }
    void put(Point world,double intensity);
    Tile writeLevels(const Grid&,Scratch&) const;
    Tile tile(const Grid&,Scratch&) const;
};
class Starfield {
    struct Star { float x,y,phase; };
    std::vector<Star> stars_;
    PointFrame frame_;
    double depth_, perspective_, brightness_;
    int direction_;
public:
    WorldBox world = previewWorld;
    explicit Starfield(const GeneratorParams&);
    static size_t storage(const GeneratorParams&);
    void sample(MediaTime);
    void update(const GeneratorParams&);
    Tile tile(const Grid& grid,Scratch& scratch) const { return frame_.tile(grid,scratch); }
};
class ParticleFlow {
    struct Position { float x,y; };
    struct Path { size_t start; int length; int phase; };
    std::vector<Path> paths_;
    std::vector<Position> positions_;
    PointFrame frame_;
    int trails_;
    double brightness_;
public:
    WorldBox world = previewWorld;
    explicit ParticleFlow(const GeneratorParams&);
    static size_t storage(const GeneratorParams&);
    void sample(MediaTime);
    void update(const GeneratorParams&);
    Tile tile(const Grid& grid,Scratch& scratch) const { return frame_.tile(grid,scratch); }
};
class Vortex {
    double radius_, rotation_, distortion_, density_, brightness_, turbulence_, lensing_;
    AsciiRamp ramp_;
    double anchorTime_{}, angleAtAnchor_{}, phase_{}, drift_{};
public:
    WorldBox world = previewWorld;
    explicit Vortex(const GeneratorParams&);
    void sample(MediaTime);
    void update(const GeneratorParams&,MediaTime);
    Tile tile(const Grid&,Scratch&) const;
};
}
