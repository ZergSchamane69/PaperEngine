#pragma once
#include "engine/universe.hpp"
#include "engine/procedural.hpp"

namespace paper {
class SurfaceNoise {
    std::vector<uint8_t> data_;
public:
    static constexpr size_t bytes = 32*32*32;
    explicit SurfaceNoise(uint32_t seed);
    double field(double x,double y,double z) const;
};
struct EarthLighting {
    universe::Vector light;
    double bodySin,bodyCos,cloudSin,cloudCos,detail,atmosphere,ambient,brightness;
    double emissionStrength{}, twilightSine = .173648, cloudOcclusion{}, texelsPerRay{};
    double sunVisibility = 1;
};
struct SurfaceSample { GlyphId level; uint32_t ink; };
SurfaceSample earthSample(const SurfaceNoise&,const AsciiRamp&,const EarthLighting&,
                          const universe::Hit&,universe::Vector ray);
uint32_t mixInk(uint32_t a,uint32_t b,double amount);
}
