#include "animation.hpp"
#include <algorithm>
#include <stdexcept>

namespace paper {
static MediaTime scaled(MediaTime delta, int64_t num, int64_t den, bool up) {
    const int64_t whole = delta.count()/den;
    const int64_t part = (delta.count()%den)*num;
    const int64_t tail = part/den + (up && part%den);
    if (whole > (MediaTime::max().count()-tail)/num) return MediaTime::max();
    return MediaTime{whole*num+tail};
}
static MediaTime saturatingAdd(MediaTime a, MediaTime b) {
    return b > MediaTime::max()-a ? MediaTime::max() : a+b;
}
MediaTime PlaybackTime::mediaAt(MediaTime active) const {
    return saturatingAdd(mediaAnchor_,scaled(std::max(active-activeAnchor_,MediaTime{}),speed_,1000,false));
}
MediaTime PlaybackTime::activeAtOrAfter(MediaTime media) const {
    return saturatingAdd(activeAnchor_,scaled(std::max(media-mediaAnchor_,MediaTime{}),1000,speed_,true));
}
void PlaybackTime::setSpeed(int64_t speed, MediaTime active) {
    if (speed < 1 || speed > maxSpeed) throw std::invalid_argument("invalid playback speed");
    if (speed == speed_) return;
    mediaAnchor_ = mediaAt(active);
    activeAnchor_ = active;
    speed_ = speed;
}
Wave::Wave() {
    std::transform(palette.begin(),palette.end(),ramp.begin(),glyphId);
}
Source makeSource(const ValidatedSpec& spec, PreparedAsset asset) {
    if (spec.type==SourceType::clip) {
        const auto area = placement(spec.origin[0],spec.origin[1],asset->width,asset->height);
        return Clip{std::move(asset),area,spec.loop};
    }
    if (spec.type==SourceType::torus)
        return Torus{placement(spec.origin[0],spec.origin[1],spec.size[0],spec.size[1]),spec.params};
    if (spec.type==SourceType::geometry) return Geometry{};
    if (spec.type==SourceType::diagnosticMap) {
        Geometry map;
        map.mode = GeometryMode::diagnosticMap;
        return map;
    }
    if (spec.type==SourceType::starfield) return Starfield{spec.params};
    if (spec.type==SourceType::particleFlow) return ParticleFlow{spec.params};
    if (spec.type==SourceType::vortex) return Vortex{spec.params};
    if (spec.type==SourceType::solarExplorer) return SolarExplorer{spec.params};
    if (spec.type==SourceType::planet) return Planet{spec.params};
    if (spec.type!=SourceType::wave) throw std::invalid_argument("unknown source type");
    Wave wave;
    wave.ramp = spec.ramp;
    wave.amplitude = spec.params.amplitude;
    wave.wavelength = spec.params.wavelength;
    wave.thickness = spec.params.thickness;
    wave.spacing = spec.params.spacing;
    return wave;
}
bool canUpdateSource(const ValidatedSpec& old,const ValidatedSpec& next) {
    if (old.type!=next.type) return false;
    if (next.type==SourceType::vortex || next.type==SourceType::solarExplorer) return true;
    const auto& a = old.params;
    const auto& b = next.params;
    if (next.type==SourceType::planet) return a.seed==b.seed;
    if (next.type==SourceType::starfield) return a.count==b.count && a.seed==b.seed;
    if (next.type==SourceType::particleFlow)
        return a.count==b.count && a.seed==b.seed && a.lifetime==b.lifetime &&
            a.turbulence==b.turbulence && a.flowStrength==b.flowStrength;
    return next.type==SourceType::wave ||
           (next.type==SourceType::torus && old.origin==next.origin && old.size==next.size);
}
void updateSource(Source& source,ValidatedSpec& current,ValidatedSpec next,MediaTime time) {
    if (auto* torus = std::get_if<Torus>(&source)) torus->update(next.params,time);
    else if (auto* stars = std::get_if<Starfield>(&source)) stars->update(next.params);
    else if (auto* flow = std::get_if<ParticleFlow>(&source)) flow->update(next.params);
    else if (auto* vortex = std::get_if<Vortex>(&source)) vortex->update(next.params,time);
    else if (auto* solar = std::get_if<SolarExplorer>(&source)) solar->update(next.params,time);
    else if (auto* planet = std::get_if<Planet>(&source)) planet->update(next.params,time);
    else if (std::holds_alternative<Wave>(source)) source = makeSource(next,{});
    current = std::move(next);
}
void setSourceWorld(Source& source,WorldBox box) {
    std::visit([&](auto& item) {
        if constexpr (requires { item.sample(MediaTime{}); item.world = box; }) item.world = box;
    },source);
}
SampleInfo prepare(Source& source, MediaTime time) {
    if (auto* clip = std::get_if<Clip>(&source)) return clip->prepare(time);
    if (auto* geometry = std::get_if<Geometry>(&source)) {
        if (geometry->mode==GeometryMode::diagnosticMap) return {0,Hold{}};
        geometry->sample(time);
    }
    else if (auto* torus = std::get_if<Torus>(&source)) torus->project(time);
    else if (auto* stars = std::get_if<Starfield>(&source)) stars->sample(time);
    else if (auto* flow = std::get_if<ParticleFlow>(&source)) flow->sample(time);
    else if (auto* vortex = std::get_if<Vortex>(&source)) vortex->sample(time);
    else if (auto* solar = std::get_if<SolarExplorer>(&source)) {
        solar->sample(time);
        if (!solar->animated(time)) return {uint64_t(time.count()),Hold{}};
    }
    else if (auto* planet = std::get_if<Planet>(&source)) planet->sample(time);
    else std::get<Wave>(source).time = time;
    return {uint64_t(time.count()),Continuous{}};
}
Tile readTile(const Source& source, const Grid& grid, Scratch& scratch) {
    if (auto* clip = std::get_if<Clip>(&source)) return clip->readTile(grid);
    if (const auto* torus = std::get_if<Torus>(&source)) return torus->tile(grid);
    if (const auto* geometry = std::get_if<Geometry>(&source)) return geometry->tile(grid,scratch);
    if (const auto* stars = std::get_if<Starfield>(&source)) return stars->tile(grid,scratch);
    if (const auto* flow = std::get_if<ParticleFlow>(&source)) return flow->tile(grid,scratch);
    if (const auto* vortex = std::get_if<Vortex>(&source)) return vortex->tile(grid,scratch);
    if (const auto* solar = std::get_if<SolarExplorer>(&source)) return solar->tile(grid,scratch);
    if (const auto* planet = std::get_if<Planet>(&source)) return planet->tile(grid,scratch);
    const auto& wave = std::get<Wave>(source);
    scratch.cells.resize(cellCount(grid.cols,grid.rows));
    const double seconds = std::chrono::duration<double>(wave.time).count();
    if (wave.amplitude==1 && wave.wavelength==1 && wave.thickness==1 && wave.spacing==23) {
        fillWave(grid,scratch.cells,seconds,wave.ramp);
    } else {
        std::ranges::fill(scratch.cells,GlyphId{});
        const int support = int(std::ceil(3.6*wave.thickness));
        const int radius = std::min(support,wave.spacing/2+1);
        for (int x = 0; x < grid.cols; ++x) {
            const double phase = (grid.firstX+x)*(.038/wave.wavelength)-seconds*1.65;
            const double crest = wave.amplitude*(5.7*std::sin(phase)+2.6*std::sin(phase*1.73+seconds*.35));
            const int whole = int(std::floor(crest));
            const double fraction = crest-whole;
            const int first = int((int64_t(whole)-grid.firstY)%wave.spacing);
            for (int y = first-wave.spacing; y < grid.rows+radius+1; y += wave.spacing) {
                for (int d = -radius; d <= radius; ++d) {
                    const int row = y+d;
                    if (row<0 || row>=grid.rows) continue;
                    const double distance = std::abs(std::remainder(d-fraction,double(wave.spacing)));
                    const int shade = std::max(0,9-int(distance*2.5/wave.thickness));
                    scratch.cells[size_t(row)*grid.cols+x] = wave.ramp[shade];
                }
            }
        }
    }
    return {cellBounds(grid),scratch.cells,size_t(grid.cols)};
}
}
