#include "earth_night.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <iterator>

namespace paper::earth {
namespace {
// Fixed J2000 mean obliquity (23.4393 degrees).
constexpr float c=.91748206f, s=.39777716f;
struct Level { int width, height, offset; };
#include "earth_night_data.inc"
static_assert(levels[0].width == atlasWidth);

double sample(const Level& level, double u, double v) {
    const double x = u*level.width - .5;
    const double y = std::clamp(v*level.height - .5, 0., double(level.height-1));
    const int col = int(std::floor(x)), row = int(y);
    const int left=col&(level.width-1), right=(col+1)&(level.width-1);
    const int next=std::min(row+1, level.height-1);
    const auto tile = [&](int xx,int yy) {
        return directory[level.offset+(yy/8)*(level.width/8)+xx/8];
    };
    const auto index=tile(left,row);
    if ((left%8)!=7 && row/8==next/8) {
        // Interior taps share one directory lookup, including the all-dark block.
        if (index==0) return 0.;
        const auto* first=blocks+64*index+(row%8)*8+left%8;
        const auto* second=first+(next-row)*8;
        return std::lerp(std::lerp(double(first[0]),double(first[1]),x-col),
                         std::lerp(double(second[0]),double(second[1]),x-col),y-row)/255.;
    }
    const auto texel = [&](int xx,int yy) {
        return double(blocks[64*tile(xx,yy)+(yy%8)*8+xx%8]);
    };
    return std::lerp(std::lerp(texel(left,row),texel(right,row),x-col),
                     std::lerp(texel(left,next),texel(right,next),x-col),y-row)/255.;
}
}

universe::Vector equatorial(universe::Vector v) {
    // Explorer uses Y-up ecliptic coordinates.
    return {c*v.z-s*v.y, s*v.z+c*v.y, -v.x};
}
universe::Vector worldVector(universe::Vector v) {
    return {-v.z,c*v.y-s*v.x,c*v.x+s*v.y};
}

double greenwichRadians(double days) {
    return std::remainder(280.46061837 + 360.98564736629*days, 360.)*std::numbers::pi/180.;
}

double nightRadiance(double longitude, double latitude, double lod) {
    const auto u = (longitude+180.)/360., v = (90.-latitude)/180.;
    const auto level = std::clamp(lod, 0., double(std::size(levels)-1));
    const auto index = size_t(level);
    const double a = sample(levels[index], u, v);
    if (level==double(index)) return a;
    return std::lerp(a, sample(levels[index+1], u, v), level-double(index));
}

double nightFactor(double normalDotSun, double twilightSine) {
    const auto t = std::clamp(-normalDotSun/twilightSine, 0., 1.);
    return t*t*(3.-2.*t);
}
} // namespace paper::earth
