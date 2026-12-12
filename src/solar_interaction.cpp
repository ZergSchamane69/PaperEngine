#include "solar_interaction.hpp"
#include <algorithm>
#include <limits>
#include <ranges>

namespace paper::solar {
namespace {
Vec wide(universe::Vector v) { return {v.x,v.y,v.z}; }
}
int PickingFrame::pick(Point world) const {
    const auto ray=universe::ray(camera,world);
    const double forward=universe::dot(ray,camera.forward);
    double nearestDepth=std::numeric_limits<double>::infinity();
    int resolved=-1, label=-1;
    const double cw=cellWidth*annotationScale, ch=cellHeight*annotationScale;
    for (int id=0;id<count;++id) {
        const auto& d=bodies[id];
        if (!d.visible) continue;
        if (world.x>=d.label.left*cw && world.x<d.label.right*cw &&
            world.y>=d.label.top*ch && world.y<d.label.bottom*ch) label=id;
        const double delta=std::hypot(d.center.x-world.x,d.center.y-world.y);
        if (d.radius<cellWidth*.7 || delta>d.bound) continue;
        double distance=std::numeric_limits<double>::infinity();
        if (const auto sphere=universe::sphereHit(d.localEye,ray,{},1)) distance=sphere->distance;
        if (id==saturn) {
            if (const auto ring=ringHit(wide(d.localEye),wide(ray),d.pole); ring && ring->distance<distance) {
                const double projection=std::max(.16,std::abs(d.pole.dot(wide(ray))));
                const double footprint=std::clamp(.33*cellHeight/(d.radius*projection),.002,.115);
                if (ringBand(ring->radius,footprint).opacity>0.) distance=ring->distance;
            }
        }
        const double depth=distance*body(id).radiusKm*forward;
        if (depth<nearestDepth) {
            nearestDepth=depth;
            resolved=id;
        }
    }
    if (satellites) {
        const SatelliteMarker* closest=nullptr;
        double best=1.;
        for (const auto& m : std::views::reverse(*satellites)) {
            const double dx=(m.center.x-world.x)/(cw*.75), dy=(m.center.y-world.y)/(ch*.75);
            const double metric=dx*dx+dy*dy;
            if (m.depth<nearestDepth && (metric<best || (closest && metric==best && m.depth<closest->depth))) {
                best=metric; closest=&m;
            }
        }
        if (closest) return count+closest->norad;
    }
    // A name is a visible annotation. A tolerance can never pick through an occluder.
    if (label>=0) return label;
    double markerDistance=ch;
    int marker=-1;
    for (int id=0;id<count;++id) {
        const auto& d=bodies[id];
        if (!d.visible || !d.marker || d.depth>=nearestDepth) continue;
        const double delta=std::hypot(d.center.x-world.x,d.center.y-world.y);
        if (delta<markerDistance || (marker>=0 && delta==markerDistance && d.depth<bodies[marker].depth)) {
            markerDistance=delta;
            marker=id;
        }
    }
    if (marker>=0 || resolved>=0) return marker>=0 ? marker : resolved;
    int skyId=-1;
    for(const auto& hit:sky) {
        if(!hit.id || hit.depth>=nearestDepth) continue;
        const double x=world.x-hit.center.x,y=world.y-hit.center.y;
        const double det=hit.axisA.x*hit.axisB.y-hit.axisA.y*hit.axisB.x;
        if(std::abs(det)<1e-8) continue;
        const double u=(x*hit.axisB.y-y*hit.axisB.x)/det,v=(hit.axisA.x*y-hit.axisA.y*x)/det;
        const bool name=world.x>=hit.label.left*cw && world.x<hit.label.right*cw &&
                        world.y>=hit.label.top*ch && world.y<hit.label.bottom*ch;
        if(name || u*u+v*v<=1.) { nearestDepth=hit.depth;skyId=hit.id; }
    }
    return skyId;
}
void Navigation::target(int id,bool overview,double overviewZoom) {
    focus=id;
    if(galactic::isPick(id)) {
        const auto& obj=galactic::object(id-galactic::firstPick);
        zoom=obj.zoom; yaw=obj.yaw; pitch=obj.pitch; return;
    }
    zoom=overview ? overviewZoom : id>=count ? 4.12 : closeZoom(id);
    if (overview) { yaw=0; pitch=54; }
}
void Navigation::returnToEarth() {
    focus=earth;
    zoom=closeZoom(earth);
    yaw=0.;
    pitch=18.;
}
void Navigation::wheel(double detents) {
    const double minimum=galactic::isPick(focus) ? galactic::minimumZoom(focus-galactic::firstPick) :
        focus>=count ? 3.45 : std::max(3.45,std::log10(1.65*body(focus).radiusKm));
    const double decadeStep=std::lerp(.18,.32,std::clamp((zoom-10.7)/3.,0.,1.));
    zoom=std::clamp(std::max(minimum,zoom)-decadeStep*speed*detents,minimum,galactic::maxZoom);
}
void Navigation::drag(Point delta) {
    yaw=std::remainder(yaw-delta.x*.32*speed,360.);
    pitch=std::clamp(pitch+delta.y*.32*speed,-85.,85.);
}
std::optional<Point> PointerDrag::move(Point p,Point threshold) {
    if (!down) return {};
    if (!dragging && click(p,threshold)) return {};
    dragging=true;
    const Point delta{p.x-last.x,p.y-last.y};
    last=p;
    return delta;
}
bool PointerDrag::click(Point p,Point threshold) const {
    return down && !dragging && std::abs(p.x-down->x)<threshold.x && std::abs(p.y-down->y)<threshold.y;
}
}

