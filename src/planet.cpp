#include "planet.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace paper {
namespace {
constexpr double turn = 2*std::numbers::pi;
constexpr double radians = std::numbers::pi/180;
constexpr double edgeWidth = 11.661903789690601; // Half the diagonal of a 12 by 20 world cell.
double seconds(MediaTime t) { return std::chrono::duration<double>(t).count(); }
double phase(double offset,double age,double speed) {
    return std::remainder(offset+age*speed,turn);
}
double smooth(double low,double high,double value) {
    const auto t = std::clamp((value-low)/(high-low),0.,1.);
    return t*t*(3-2*t);
}

}
Planet::Planet(const GeneratorParams& p)
    : material_(uint32_t(p.seed)), stars_(maxStars), points_(maxStars,p.ramp),
      rotation_(p.rotation), orbitSpeed_(p.orbitSpeed), ramp_(p.ramp) {
    const auto seed = uint32_t(p.seed);
    for (uint32_t i=0;i<stars_.size();++i) {
        const double y = 2*seededUnit(seed,i,41)-1;
        const double angle = turn*seededUnit(seed,i,42);
        const double radius = std::lerp(24.,64.,seededUnit(seed,i,43));
        const double plane = radius*std::sqrt(1-y*y);
        const double magnitude = seededUnit(seed,i,44);
        stars_[i] = {{float(plane*std::cos(angle)),float(radius*y),float(plane*std::sin(angle))},
                     float(.07+.40*magnitude*magnitude*magnitude*magnitude)};
    }
    update(p,{});
}

size_t Planet::storage(const GeneratorParams&) {
    return SurfaceNoise::bytes+maxStars*sizeof(Star)+PointFrame::storage(maxStars);
}

void Planet::update(const GeneratorParams& p,MediaTime time) {
    if (rotation_!=p.rotation || orbitSpeed_!=p.orbitSpeed) {
        const auto now = seconds(time);
        bodyAtAnchor_ = phase(bodyAtAnchor_,now-anchor_,rotation_);
        orbitAtAnchor_ = phase(orbitAtAnchor_,now-anchor_,orbitSpeed_);
        anchor_ = now;
        rotation_ = p.rotation;
        orbitSpeed_ = p.orbitSpeed;
    }
    framingX_ = p.framingX;
    fov_ = p.cameraFov;
    distance_ = p.cameraDistance;
    azimuth_ = p.lightAzimuth;
    elevation_ = p.lightElevation;
    ambient_ = p.ambient;
    brightness_ = p.brightness;
    detail_ = p.surfaceDetail;
    atmosphere_ = p.atmosphere;
    earthSurface_ = p.earthSurface;
    earthLongitude_ = p.earthLongitude*radians;
    starCount_ = p.count;
    ramp_ = AsciiRamp(p.ramp);
    points_.ramp(p.ramp);
}

void Planet::sample(MediaTime time) {
    const auto age = seconds(time)-anchor_;
    const auto angle = phase(bodyAtAnchor_,age,rotation_) + (earthSurface_ ? earthLongitude_ : 0);
    sinBody_ = std::sin(angle);
    cosBody_ = std::cos(angle);
    if (earthSurface_) {
        const auto cloudAngle = std::remainder(angle + seconds(time)*.003,turn);
        cloudSin_ = std::sin(cloudAngle);
        cloudCos_ = std::cos(cloudAngle);
    }
    camera_ = universe::orbit(world,framingX_,fov_,distance_,phase(orbitAtAnchor_,age,orbitSpeed_));
    radiusOnScreen_ = camera_.focalLength/std::sqrt(distance_*distance_-1);
    const double a = azimuth_*radians, h = elevation_*radians;
    light_ = {float(std::cos(h)*std::sin(a)),float(std::sin(h)),float(-std::cos(h)*std::cos(a))};
    points_.clear();
    for (const auto& star : std::span(stars_).first(size_t(starCount_))) {
        const auto point = universe::project(camera_,star.position);
        if (!point || point->x<world.first.x-cellWidth || point->x>=world.last.x+cellWidth ||
            point->y<world.first.y-cellHeight || point->y>=world.last.y+cellHeight) continue;
        const universe::Vector offset{star.position.x-camera_.eye.x,star.position.y-camera_.eye.y,star.position.z-camera_.eye.z};
        const auto attenuation = 1/(1+.00015*universe::dot(offset,offset));
        points_.put(*point,star.brightness*attenuation*brightness_);
    }
}

double Planet::shade(const universe::Hit& hit,universe::Vector direction) const {
    const auto n = hit.normal;
    const double day = std::max(0.,universe::dot(n,light_));
    if (day==0 && ambient_==0) return 0;
    const double view = std::clamp(-universe::dot(n,direction),0.,1.);
    const double footprint = cellHeight/std::max(1.,radiusOnScreen_*std::max(.15,view));
    const double shoreDetail = detail_*(1-smooth(.5,1.,4*footprint));
    const double cloudDetail = detail_*(1-smooth(.5,1.,8*footprint));
    const double x = n.x*cosBody_-n.z*sinBody_;
    const double z = n.x*sinBody_+n.z*cosBody_;
    const double y = n.y;
    const double low = material_.field(2*x+9.24,2*y+10.38,2*z+15.53);
    const double high = std::lerp(.5,material_.field(4*x+1.7,4*y+5.8,4*z+2.3),shoreDetail);
    const double land = smooth(.46,.57,.72*low+.28*high);
    const double clouds = material_.field(3.8*x+.8*y+20.1,7*y+21.3,3.8*z-1.25*y+20.7);
    const double coverage = cloudDetail*smooth(.48,.71,clouds);
    const double surface = std::lerp(.28,.73,land);
    const double albedo = std::lerp(surface,.98,coverage);
    const double rim = 1-view;
    const auto intensity = std::min(1.,albedo*(ambient_+(1-ambient_)*day)+atmosphere_*rim*rim*rim*day);
    return intensity*(1.5-.5*intensity)*brightness_;
}

Tile Planet::tile(const Grid& grid,Scratch& scratch) const {
    auto tile = points_.writeLevels(grid,scratch);
    if (earthSurface_) {
        scratch.ink.resize(scratch.cells.size());
        std::ranges::fill(scratch.ink,0u);
        tile.ink = scratch.ink;
    }
    const auto area = tile.world;
    const auto stride = tile.stride;
    const auto col = [&](double x) { return x/cellWidth-.5; };
    const auto row = [&](double y) { return y/cellHeight-.5; };
    const auto c = camera_.principal;
    const double outer = radiusOnScreen_+edgeWidth;
    const double inner = std::max(0.,radiusOnScreen_-edgeWidth);
    const auto left = int(std::clamp(std::ceil(col(c.x-outer)),double(area.left),double(area.right)));
    const auto right = int(std::clamp(std::floor(col(c.x+outer))+1,double(area.left),double(area.right)));
    const auto top = int(std::clamp(std::ceil(row(c.y-outer)),double(area.top),double(area.bottom)));
    const auto bottom = int(std::clamp(std::floor(row(c.y+outer))+1,double(area.top),double(area.bottom)));
    const auto sample = [&](Point screen,GlyphId background) -> SurfaceSample {
        const auto direction = universe::ray(camera_,screen);
        const auto hit = universe::sphereHit(camera_.eye,direction,{},1);
        if (!hit) return {background,0};
        if (earthSurface_) return earthSample(material_,ramp_,{light_,sinBody_,cosBody_,cloudSin_,cloudCos_,
            detail_,atmosphere_,ambient_,brightness_},*hit,direction);
        return {ramp_.level(shade(*hit,direction)),0};
    };
    for (int y=top;y<bottom;++y) {
        for (int x=left;x<right;++x) {
            const Point point{(x+.5)*cellWidth,(y+.5)*cellHeight};
            const double dx = point.x-c.x, dy = point.y-c.y;
            const double distanceSquared = dx*dx+dy*dy;
            if (distanceSquared>outer*outer) continue;
            const auto index = size_t(y-area.top)*stride+size_t(x-area.left);
            auto& cell = scratch.cells[index];
            if (distanceSquared<inner*inner) {
                const auto center = sample(point,cell);
                cell = center.level;
                if (earthSurface_) scratch.ink[index] = center.ink;
            } else {
                unsigned sum{};
                unsigned colored{};
                uint32_t ink{};
                for (const double sy : {-cellHeight*.25,cellHeight*.25}) {
                    for (const double sx : {-cellWidth*.25,cellWidth*.25}) {
                        const auto corner = sample({point.x+sx,point.y+sy},cell);
                        sum += corner.level;
                        if (corner.ink) ink = mixInk(ink,corner.ink,1./++colored);
                    }
                }
                cell = GlyphId((sum+2)/4);
                if (earthSurface_) scratch.ink[index] = ink;
            }
        }
    }
    for (auto& cell : scratch.cells) cell = ramp_[cell];
    return tile;
}
}
