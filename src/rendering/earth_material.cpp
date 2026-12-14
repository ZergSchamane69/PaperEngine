#include "earth_material.hpp"
#include "earth_land.hpp"
#include "earth_night.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace paper {
namespace {
constexpr double radians = std::numbers::pi/180;
double smooth(double low,double high,double value) {
    const auto t = std::clamp((value-low)/(high-low),0.,1.);
    return t*t*(3-2*t);
}

double landCoverage(double longitude,double latitude) {
    const auto x = longitude + 179.5, y = std::clamp(89.5-latitude,0.,179.);
    const int col = int(std::floor(x)), row = int(y);
    const auto land = [](int column,int line) {
        const auto wrapped = (column+360)%360;
        const auto bits = earthLand[size_t(line)*45+size_t(wrapped/8)];
        return double((bits>>(wrapped%8))&1);
    };
    const auto u = x-col;
    const auto v = y-row;
    const auto next = std::min(row+1,179);
    return std::lerp(std::lerp(land(col,row),land(col+1,row),u),
                     std::lerp(land(col,next),land(col+1,next),u),v);
}

double region(double lon,double lat,double lonCenter,double latCenter,double width,double height) {
    const auto dy = lat-latCenter;
    if (std::abs(dy)>=height) return 0;
    // Longitudes differ by at most one revolution. The sign at ±180 is immaterial.
    const auto delta = std::abs(lon-lonCenter);
    const auto dx = delta>180. ? 360.-delta : delta;
    if (dx>=width) return 0;
    const auto x = dx/width, y = dy/height;
    return 1-smooth(.18,1.,x*x+y*y);
}

// All inputs to the material's colour ramps are finite and non-negative.
int roundPositive(double value) {
    const int whole=int(value);
    return whole+(value-whole>=.5);
}
double quantize(double value,int steps) { return double(roundPositive(value*steps))/steps; }
}

uint32_t mixInk(uint32_t a,uint32_t b,double amount) {
    const auto channel = [&](int shift) {
        return uint32_t(std::lerp(double((a>>shift)&255),double((b>>shift)&255),amount)+.5);
    };
    return (channel(16)<<16)|(channel(8)<<8)|channel(0);
}

SurfaceNoise::SurfaceNoise(uint32_t seed) : data_(bytes) {
    for (uint32_t i=0;i<data_.size();++i) data_[i] = uint8_t(seededUnit(seed,i,31)*256);
}
double SurfaceNoise::field(double x,double y,double z) const {
    const int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
    const double fx = smooth(0,1,x-ix), fy = smooth(0,1,y-iy), fz = smooth(0,1,z-iz);
    const auto at = [&](int dx,int dy,int dz) {
        const auto index = size_t(((iz+dz)&31)*32+((iy+dy)&31))*32+size_t((ix+dx)&31);
        return double(data_[index]);
    };
    const auto plane = [&](int dz) {
        return std::lerp(std::lerp(at(0,0,dz),at(1,0,dz),fx),
                         std::lerp(at(0,1,dz),at(1,1,dz),fx),fy);
    };
    return std::lerp(plane(0),plane(1),fz)/255;
}

SurfaceSample earthSample(const SurfaceNoise& noise,const AsciiRamp& ramp,const EarthLighting& state,
                          const universe::Hit& hit,universe::Vector direction) {
    const auto n = hit.normal;
    const auto sun = universe::dot(n,state.light);
    const auto view = std::clamp(-universe::dot(n,direction),0.,1.);
    const auto day = smooth(-.14,.50,sun)*state.sunVisibility;
    const auto rim = (1-view)*(1-view)*(1-view);
    const auto haze = std::clamp(state.atmosphere*2.6*rim*smooth(-.4,.45,sun)*state.sunVisibility,0.,.8);
    if (day==0 && state.ambient==0 && haze==0 && state.emissionStrength==0) return {};

    const auto x = n.x*state.bodyCos-n.z*state.bodySin;
    const auto z = n.x*state.bodySin+n.z*state.bodyCos;
    const auto longitude = std::atan2(x,-z)/radians;
    const auto latitude = std::asin(std::clamp(double(n.y),-1.,1.))/radians;
    const auto coast = quantize(landCoverage(longitude,latitude),4);
    const auto sea = mixInk(0x2F76BF,0x438FC4,quantize(smooth(.05,.72,view),4));
    auto surface = sea;
    if (coast>0) {
        const auto dry = std::max({region(longitude,latitude,17,23,39,16),
            region(longitude,latitude,49,25,22,15),region(longitude,latitude,82,42,29,13),
            region(longitude,latitude,133,-25,20,12),region(longitude,latitude,-112,33,17,11)});
        const auto vegetation = mixInk(0x527B41,0xC39C63,quantize(dry,5));
        const auto ice = std::max(smooth(65,76,-latitude),region(longitude,latitude,-41,74,25,17));
        const auto land = mixInk(vegetation,0xDCEDF0,quantize(ice,5));
        surface = mixInk(sea,land,coast);
    }

    const auto cloudX = n.x*state.cloudCos-n.z*state.cloudSin;
    const auto cloudZ = n.x*state.cloudSin+n.z*state.cloudCos;
    const auto cloudY = n.y;
    const auto bands = noise.field(4*cloudX+1.9*cloudY+20.1,10*cloudY+21.3,4*cloudZ-.8*cloudY+20.7);
    const auto breakup = noise.field(8*cloudX+1.5,9*cloudY+3.1,8*cloudZ+6.2);
    const auto cloudCover = state.detail*.92*smooth(.55,.76,.73*bands+.27*breakup);
    const auto clouds = quantize(cloudCover,6);
    const auto albedo = mixInk(surface,0xF5FAFF,clouds);
    const auto light = std::clamp(state.ambient+(1-state.ambient)*day*(.69+.31*std::max(0.,sun)),0.,1.);
    const auto ink = mixInk(mixInk(0x050C19,albedo,quantize(light,20)),0x76D0FF,quantize(haze,12));
    const auto density = (.28+.40*day+.15*std::max(0.,sun)+.15*clouds+.18*haze)*state.brightness;
    if (sun>=0 || state.emissionStrength==0) return {ramp.level(density),ink};

    // Area-equivalent texture footprint: compensate for foreshortening and meridian convergence.
    const double cosLatitude = std::sqrt(std::max(0.,1.-double(n.y)*n.y));
    const double footprint = state.texelsPerRay*hit.distance /
        std::sqrt(std::max(.04,view)*std::max(.05,cosLatitude));
    const double radiance = earth::nightRadiance(longitude,latitude,std::log2(std::max(1.,footprint)));
    const double energy = radiance*state.emissionStrength*earth::nightFactor(sun,state.twilightSine)*
                          (1.-state.cloudOcclusion*cloudCover);
    // Bounded exposure lifts RGB and glyph coverage together. The night signal remains independent of albedo.
    if (energy==0) return {ramp.level(density),ink};
    const double emission = energy/(.23+energy);
    const auto channel = [&](int shift,double warmth) {
        const auto base = (ink>>shift)&255;
        const double value=base+(255-base)*warmth*emission;
        // RGB bands keep adjacent city glyphs on a shared DirectWrite brush.
        // Intensity also drives the glyph ramp, independently of the ink bands.
        return std::clamp(uint32_t(roundPositive(value/12))*12,base,255u);
    };
    const auto litInk = (channel(16,1.)<<16)|(channel(8,.79)<<8)|channel(0,.46);
    return {ramp.level(std::lerp(density,1.,emission)),litInk};
}

}
