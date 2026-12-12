#pragma once
#include "solar_interaction.hpp"

namespace paper::galactic {
// Cached integrated light on the common physical grid; prepared once for every output.
class GalaxyField {
public:
    static constexpr int atlasSide=160, maxCells=49152, maxSteps=8;
    static constexpr uint8_t distantPopulation=254, nearerPopulation=255;
    struct Pixel { uint8_t level{},population{}; bool milk{}; };
    struct Stats { size_t cells{}, raySamples{}, atlasBytes{}; bool reused{}; };
    void prepare(WorldBox,const universe::Camera&,Location,double logKm,double annotationScale);
    Pixel at(int col,int row) const;
    static Pixel milkyWaySky(Vec direction);
    const auto& hits() const { return hits_; }
    const auto& stats() const { return stats_; }
private:
    struct Matter { uint8_t light{},dust{}; };
    static const std::vector<Matter>& milkyWayAtlas();
    static Pixel milkyRay(Vec eye,Vec ray,double exposure,size_t* samples=nullptr);
    void prepareOrion(const universe::Camera&,Location,double fade,int rows);
    static void makeAtlas(std::vector<Matter>&,int id);
    static std::array<double,2> sample(const std::vector<Matter>&,double x,double y);
    void prepareDeepSky(const universe::Camera&,Location,double fade,int rows);
    std::array<std::vector<Matter>,3> atlases_;
    std::vector<Pixel> pixels_;
    std::array<solar::SkyHit,count> hits_{};
    Rect area_{};
    int stride_{},step_{};
    Location lastEye_{};
    universe::Camera lastCamera_{};
    double lastFade_{},lastDeepFade_{},lastAnnotation_{};
    Stats stats_{};
};
uint32_t populationColor(unsigned index,double grain);
}
