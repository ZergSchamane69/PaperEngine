#pragma once
#include "procedural.hpp"
#include "rendering/earth_material.hpp"

namespace paper {
class Planet {
    struct Star { universe::Vector position; float brightness; };
    static constexpr int maxStars = 2048;
    SurfaceNoise material_;
    std::vector<Star> stars_;
    PointFrame points_;
    universe::Camera camera_{};
    universe::Vector light_{};
    double framingX_, fov_, distance_, rotation_, orbitSpeed_;
    double azimuth_, elevation_, ambient_, brightness_;
    double anchor_{}, bodyAtAnchor_{}, orbitAtAnchor_{};
    double sinBody_{}, cosBody_{}, radiusOnScreen_{};
    double detail_, atmosphere_;
    bool earthSurface_{};
    double earthLongitude_{}, cloudSin_{}, cloudCos_{};
    int starCount_;
    AsciiRamp ramp_;
    double shade(const universe::Hit&, universe::Vector direction) const;
public:
    WorldBox world = previewWorld;
    explicit Planet(const GeneratorParams&);
    static size_t storage(const GeneratorParams&);
    void sample(MediaTime);
    void update(const GeneratorParams&,MediaTime);
    Tile tile(const Grid&,Scratch&) const;
};
}
