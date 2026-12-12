#pragma once
#include "core.hpp"
#include "parameters.hpp"
#include <array>

namespace paper {
struct Torus {
    explicit Torus(CellRect area, const GeneratorParams& params = {});
    void project(MediaTime);
    Tile tile(const Grid&) const;
    void update(const GeneratorParams&,MediaTime);
private:
    struct Point { double x,y,z,nx,ny,nz,cu,su; };
    static const std::array<Point,45*53>& mesh();
    CellRect area_;
    std::vector<GlyphId> cells_;
    std::vector<float> depth_;
    double rotationX_ = .75, rotationY_ = .43, major_ = 3, tube_ = 1, zoom_ = 1, brightness_ = 1;
    double anchorTime_{}, angleX_{}, angleY_{};
    bool reanchored_{};
    std::array<double,3> light_{.35,-.45,-.82};
    std::array<GlyphId,95> shades_{};
    size_t shadeCount_{};
    void setAppearance(const GeneratorParams&);
};
}
