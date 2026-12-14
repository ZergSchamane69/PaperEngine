#include "solar_explorer.hpp"
#include <algorithm>

namespace paper {
void SolarExplorer::loadSatellites(const GeneratorParams& p) {
    tracked_.reset(); markers_.reset(); trailId_=0; satellites_.clear();
    catalog_={};
    if(!p.satelliteGroup) {
        markerPool_={}; satelliteAxes_.reset();
        decltype(trail_){}.swap(trail_);
        decltype(satellites_){}.swap(satellites_);
        decltype(satelliteLines_){}.swap(satelliteLines_);
        return;
    }
    try { catalog_=sat::load(sat::Group(p.satelliteGroup),sat::cacheRoot()); }
    catch(const std::exception&){catalog_.warning="Cache unavailable";}
    satellites_.reserve(catalog_.entries.size());
}
std::string SolarExplorer::objectName(int id) const {
    if(galactic::isPick(id)) return std::string(galactic::object(id-galactic::firstPick).name);
    if(id>=0 && id<solar::count) return std::string(solar::body(id).label);
    if(auto s=catalog_.find(id-solar::count)) return s->elements.name;
    return "NORAD "+std::to_string(id-solar::count);
}
void SolarExplorer::sampleSatellites(double distance) {
    tracked_.reset(); satellites_.clear(); markers_.reset(); satelliteLines_.clear();
    if(params_.focusBody!=solar::earth || distance>2e6 || catalog_.entries.empty()) return;
    const auto utc=astro::rotationDay(day_);
    satelliteAxes_.emplace(day_);
    for(const auto& s:catalog_.entries) {
        const auto state=sat::propagate(s,utc);
        if(!state) continue;
        satellites_.push_back({s.elements.norad,s.elements.family,satelliteAxes_->world(state->km)});
        if(s.elements.norad==params_.focusSatellite) tracked_=state;
    }
}
void SolarExplorer::projectSatellites() {
    if(satellites_.empty()) return;
    for(auto& slot:markerPool_) {
        if(!slot || slot.use_count()==1) {
            if(!slot) {slot=std::make_shared<std::vector<solar::SatelliteMarker>>();slot->reserve(sat::limit);}
            markers_=slot; break;
        }
    }
    if(!markers_) markers_=std::make_shared<std::vector<solar::SatelliteMarker>>();
    markers_->clear();
    const auto earth=frame_.position[solar::earth],eye=eye_-earth;
    const auto visible=[&](solar::Vec v){return !sat::occulted(eye,v);};
    constexpr uint32_t colors[]{0xfadc9c,0x93d9ed,0xa9d6af,0xe1bfe8};
    for(const auto& [norad,family,position]:satellites_) {
        if(!visible(position)) continue;
        double depth{};
        const auto point=project(earth+position,depth);
        if(point && point->x>=world.first.x && point->x<world.last.x && point->y>=world.first.y && point->y<world.last.y)
            markers_->push_back({*point,depth,norad,colors[int(family)]});
    }
    // Draw distant markers first. Docked station components can occupy one glyph.
    std::ranges::sort(*markers_,[&](const auto& a,const auto& b){
        if(a.depth!=b.depth) return a.depth>b.depth;
        const auto priority=[&](int id){return id==params_.focusSatellite ? 2 : id==sat::issId ? 1 : 0;};
        return priority(a.norad)<priority(b.norad);
    });
    if(!params_.satelliteOrbit) return;
    const auto* target=catalog_.find(params_.focusSatellite ? params_.focusSatellite : sat::issId);
    if(!target) return;
    constexpr int steps=192;
    const auto utc=astro::rotationDay(day_),period=1./target->elements.motion;
    if(trailId_!=target->elements.norad || std::abs(utc-trailDay_)>period/64.) {
        trailId_=target->elements.norad;trailDay_=utc;trail_.clear();trail_.reserve(steps+1);
        for(int j=0;j<=steps;++j) {
            const auto time=utc+period*(double(j)/steps-.5);
            auto state=sat::propagate(*target,time);
            if(!state) {trail_.clear();break;}
            trail_.push_back(satelliteAxes_->world(state->km));
        }
    }
    std::optional<Point> previous;
    for(const auto& point:trail_) {
        double depth{};
        auto p=visible(point) ? project(earth+point,depth) : std::nullopt;
        // Reject points outside a one-cell margin before rasterizing near the camera plane.
        if(p && (p->x<world.first.x-cellWidth || p->x>world.last.x+cellWidth ||
                 p->y<world.first.y-cellHeight || p->y>world.last.y+cellHeight)) p.reset();
        if(p && previous) satelliteLines_.push_back({*previous,*p});
        previous=p;
    }
}
}
