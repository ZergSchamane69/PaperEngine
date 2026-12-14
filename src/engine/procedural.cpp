#include "procedural.hpp"
#include "planet.hpp"
#include "explorer/solar_explorer.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace paper {
namespace {
constexpr double turn = 2*std::numbers::pi;
constexpr int stepsPerSecond = 60;
constexpr size_t maxTrailStamps = 13;
}
double seededUnit(uint32_t seed,uint32_t id,uint32_t stream) {
    uint32_t bits = seed + id*0x9e3779b9u + stream*0x85ebca6bu;
    bits = (bits^(bits>>16))*0x7feb352du;
    bits = (bits^(bits>>15))*0x846ca68bu;
    return double(bits^(bits>>16))/4294967296.0;
}
namespace {
double fraction(double n) { return n-std::floor(n); }
double fade(double edge) {
    const double t = std::clamp(edge,0.,1.);
    return t*t*(3-2*t);
}
int maxPathLength(const GeneratorParams& p) {
    return int(std::ceil(p.lifetime*stepsPerSecond))+43;
}
Tile clearedTile(const Grid& grid,Scratch& scratch) {
    scratch.cells.resize(cellCount(grid.cols,grid.rows));
    std::ranges::fill(scratch.cells,GlyphId{});
    return {cellBounds(grid),scratch.cells,size_t(grid.cols)};
}
}

bool usesWorldLayout(SourceType type) {
    return type==SourceType::starfield || type==SourceType::particleFlow || type==SourceType::vortex || type==SourceType::planet || type==SourceType::solarExplorer;
}
size_t proceduralBytes(SourceType type,const GeneratorParams& params) {
    if (type==SourceType::starfield) return Starfield::storage(params);
    if (type==SourceType::particleFlow) return ParticleFlow::storage(params);
    if (type==SourceType::solarExplorer) return SolarExplorer::storage()+sat::storageBudget(sat::Group(params.satelliteGroup));
    if (type==SourceType::planet) return Planet::storage(params);
    return 0;
}
AsciiRamp::AsciiRamp(std::wstring_view ramp) : count_(ramp.size()) {
    std::ranges::transform(ramp,glyphs_.begin(),[](wchar_t ch) { return glyphId(char(ch)); });
}
GlyphId AsciiRamp::level(double intensity) const {
    return GlyphId(std::clamp(intensity,0.,1.)*double(count_-1)+.5);
}
PointFrame::PointFrame(size_t capacity,std::wstring_view ramp) : ramp_(ramp) {
    stamps_.reserve(capacity);
}
void PointFrame::put(Point world,double intensity) {
    const auto level = ramp_.level(intensity);
    if (level==0) return;
    const auto x = std::floor(world.x/cellWidth), y = std::floor(world.y/cellHeight);
    if (x < INT32_MIN || x > INT32_MAX || y < INT32_MIN || y > INT32_MAX) return;
    stamps_.push_back({int(x),int(y),level});
}
Tile PointFrame::writeLevels(const Grid& grid,Scratch& scratch) const {
    const auto tile = clearedTile(grid,scratch);
    for (const auto& p : stamps_) {
        if (p.x<tile.world.left || p.x>=tile.world.right || p.y<tile.world.top || p.y>=tile.world.bottom) continue;
        auto& cell = scratch.cells[size_t(p.y-grid.firstY)*tile.stride+size_t(p.x-grid.firstX)];
        cell = std::max(cell,p.level);
    }
    return tile;
}
Tile PointFrame::tile(const Grid& grid,Scratch& scratch) const {
    const auto tile = writeLevels(grid,scratch);
    for (auto& cell : scratch.cells) cell = ramp_[cell];
    return tile;
}

size_t Starfield::storage(const GeneratorParams& p) {
    return size_t(p.count)*sizeof(Star)+PointFrame::storage(size_t(p.count));
}
Starfield::Starfield(const GeneratorParams& p)
    : stars_(size_t(p.count)), frame_(stars_.size(),p.ramp), depth_(p.depth),
      perspective_(p.perspective), brightness_(p.brightness), direction_(p.direction) {
    for (size_t i=0;i<stars_.size();++i)
        stars_[i] = {float(seededUnit(p.seed,uint32_t(i),0)-.5),float(seededUnit(p.seed,uint32_t(i),1)-.5),
                     float(seededUnit(p.seed,uint32_t(i),2))};
}
void Starfield::sample(MediaTime time) {
    frame_.clear();
    const auto size = world.mapPoint(world.last);
    const double seconds = std::chrono::duration<double>(time).count();
    const double drift = std::fmod(seconds*.09,1.);
    for (const auto& star : stars_) {
        const bool reverse = direction_==1;
        const double age = fraction(star.phase+(reverse ? -drift : drift));
        const double z = std::lerp(depth_,.34,age);
        const double view = perspective_*depth_/z;
        double u = star.x*view+.5;
        const double v = star.y*view+.5;
        if (direction_>=2) u += (direction_==2 ? .28 : -.28)*age;
        if (u<0 || u>=1 || v<0 || v>=1) continue;
        const double edge = std::min({u,v,1-u,1-v});
        const double intensity = (.28+.72*age)*fade(age*12)*fade((1-age)*15)*fade(edge*55)*brightness_;
        frame_.put({world.first.x+u*size.x,world.first.y+v*size.y},intensity);
    }
}
void Starfield::update(const GeneratorParams& p) {
    depth_ = p.depth;
    perspective_ = p.perspective;
    brightness_ = p.brightness;
    direction_ = p.direction;
    frame_.ramp(p.ramp);
}

size_t ParticleFlow::storage(const GeneratorParams& p) {
    return size_t(p.count)*(sizeof(Path)+size_t(maxPathLength(p))*sizeof(Position))+
        PointFrame::storage(size_t(p.count)*maxTrailStamps);
}
ParticleFlow::ParticleFlow(const GeneratorParams& p)
    : paths_(size_t(p.count)), frame_(paths_.size()*maxTrailStamps,p.ramp),
      trails_(p.showTrails ? p.trails : 0), brightness_(p.brightness) {
    positions_.reserve(paths_.size()*size_t(maxPathLength(p)));
    const auto velocity = [&](double x,double y) -> Point {
        const double a = turn*(x*1.7+y*.6), b = turn*(y*2.2-x*.8);
        return {(.19+p.turbulence*(.062*std::sin(a)+.090*std::cos(b)))*p.flowStrength,
                p.turbulence*(-.087*std::sin(a)+.044*std::cos(b))*p.flowStrength};
    };
    for (size_t i=0;i<paths_.size();++i) {
        const int length = maxPathLength(p)-int(seededUnit(p.seed,uint32_t(i),5)*42);
        paths_[i] = {positions_.size(),length,int(seededUnit(p.seed,uint32_t(i),6)*length)};
        double x = seededUnit(p.seed,uint32_t(i),0), y = seededUnit(p.seed,uint32_t(i),1);
        for (int step=0;step<length;++step) {
            positions_.push_back({float(fraction(x)),float(fraction(y))});
            const auto first = velocity(x,y);
            const auto mid = velocity(x+first.x/120,y+first.y/120);
            x += mid.x/stepsPerSecond;
            y += mid.y/stepsPerSecond;
        }
    }
}
void ParticleFlow::sample(MediaTime time) {
    frame_.clear();
    const auto size = world.mapPoint(world.last);
    const auto seconds = time.count()/1000000, micros = time.count()%1000000;
    const auto partial = micros*stepsPerSecond;
    const double substep = double(partial%1000000)/1000000;
    for (const auto& path : paths_) {
        const int head = int(((seconds%path.length)*stepsPerSecond+partial/1000000+path.phase)%path.length);
        for (int i=0;i<=trails_;++i) {
            const int step = head-i*3;
            if (step<0) break;
            const auto a = positions_[path.start+size_t(step)];
            const auto b = positions_[path.start+size_t(std::min(step+1,path.length-1))];
            if (std::abs(b.x-a.x)>.5 || std::abs(b.y-a.y)>.5) continue;
            const double x = std::lerp(double(a.x),double(b.x),substep);
            const double y = std::lerp(double(a.y),double(b.y),substep);
            const double edge = std::min({x,y,1-x,1-y});
            const double age = double(std::min(step,path.length-1-step))/12;
            const double intensity = fade(edge*40)*fade(age)*brightness_*(1-double(i)/(trails_+1));
            frame_.put({world.first.x+x*size.x,world.first.y+y*size.y},intensity);
        }
    }
}
void ParticleFlow::update(const GeneratorParams& p) {
    trails_ = p.showTrails ? p.trails : 0;
    brightness_ = p.brightness;
    frame_.ramp(p.ramp);
}

}
