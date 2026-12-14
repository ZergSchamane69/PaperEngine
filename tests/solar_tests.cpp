#include "engine/animation.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace paper;
using namespace std::chrono_literals;
namespace {
void check(bool value,const char* message) { if (!value) throw std::runtime_error(message); }
const Grid canvas({-720,-360,1440,720});
const WorldBox world{{-720,-360},{1440,720}};
const Point center{360,180};
GeneratorParams defaults() { auto p=generator(SourceType::solarExplorer)->defaults; p.daysPerSecond=0; return p; }
void splitTiles(const SolarExplorer& s) {
    Scratch full,part;
    auto ref=s.tile(canvas,full);
    for (Rect box : {Rect{-720,-91,61,720},{61,-360,1000,340},{1000,-245,1440,720}}) {
        Grid grid(box);
        auto a=crop(ref,grid), b=s.tile(grid,part);
        check(a.world==b.world,"crop extent");
        for (int y=0;y<a.world.height();++y) for (int x=0;x<a.world.width();++x) {
            const auto i=y*a.stride+x, j=y*b.stride+x;
            check(a.storage[i]==b.storage[j] && a.ink[i]==b.ink[j],"glyph or colour seam");
        }
    }
}
Point screen(int id,const GeneratorParams& p,double day) {
    const auto pos=solar::positions(day);
    constexpr double rad=std::numbers::pi/180;
    const double pitch=p.pitch*rad,yaw=p.yaw*rad;
    solar::Vec out{std::cos(pitch)*std::sin(yaw),std::sin(pitch),-std::cos(pitch)*std::cos(yaw)};
    solar::Vec right{std::cos(yaw),0,std::sin(yaw)};
    solar::Vec up{-std::sin(yaw)*std::sin(pitch),std::cos(pitch),std::cos(yaw)*std::sin(pitch)};
    const auto offset=pos[id]-pos[p.focusBody];
    const auto distance=std::pow(10.,p.logDistance)-out.dot(offset);
    const auto f=1080/(2*std::tan(24*rad));
    return {center.x+f*offset.dot(right)/distance,center.y-f*offset.dot(up)/distance};
}
}
int main() try {
    using namespace solar;
    for (double day : {-1095.,0.,365.25,36525.}) {
        const auto pos=keplerPositions(day);
        for (int i=1;i<count;++i) {
            const auto& b=body(i);
            const auto local=pos[i]-pos[b.parent];
            check(local.length()>=b.axisKm*(1-b.eccentricity)-.001 &&
                  local.length()<=b.axisKm*(1+b.eccentricity)+.001,"periapsis/apoapsis");
            const auto after=keplerPositions(day+b.periodDays);
            check((after[i]-after[b.parent]-local).length()<.01,"Kepler closure in parent frame");
        }
    }
    auto p=defaults();
    auto preset=p;
    preset.epochDay=.29;
    SolarExplorer unopened(preset);
    check(unopened.simulationDay()==.29,"preset epoch lost before first visible frame");
    preset.epochDay=.31;
    unopened.update(preset,1s);
    check(unopened.simulationDay()==.31,"Apply used stale date from a covered preview");
    Source timeline=SolarExplorer(p);
    auto& staticScene=std::get<SolarExplorer>(timeline);
    check(std::holds_alternative<Hold>(prepare(timeline,0s).next),"frozen camera must stop scheduling");
    auto moving=p;
    moving.yaw=32;
    staticScene.update(moving,0s);
    check(std::holds_alternative<Continuous>(prepare(timeline,50ms).next),"paused clock stopped camera flight");
    check(std::holds_alternative<Hold>(prepare(timeline,1s).next),"settled camera kept scheduling");
    moving.daysPerSecond=.001;
    staticScene.update(moving,1s);
    check(std::holds_alternative<Continuous>(prepare(timeline,2s).next),"simulation did not resume");
    SolarExplorer scene(p);
    scene.world=world;
    scene.sample(0s);
    check(scene.pick(center)==earth,"Earth initial focus");
    splitTiles(scene);
    Scratch baseline,next;
    scene.tile(canvas,baseline);
    scene.sample(60s);
    scene.tile(canvas,next);
    check(baseline.cells==next.cells && baseline.ink==next.ink,"frozen epoch changed");
    p.logDistance=6.1; scene.update(p,60s); scene.sample(60s); scene.tile(canvas,next);
    check(baseline.ink==next.ink,"wheel jumps on first frame");
    scene.sample(62s);
    check(scene.pick(center)==earth && scene.pick(screen(moon,p,0))==moon,"Moon location at intermediate zoom");
    p.focusBody=sun; p.logDistance=systemZoom; p.pitch=54;
    scene.update(p,62s); scene.sample(66s);
    check(scene.pick(center)==sun && scene.pick(screen(neptune,p,0))==neptune,"outer system picking");
    splitTiles(scene);
    scene.tile(canvas,baseline);
    check(std::ranges::count(baseline.ink,0x50657bu)>100,"visible orbit paths");
    scene.annotationScale(4);
    scene.sample(66s);
    const Projection preview{{0,0,540,270},{.25,-720,-360}};
    std::array<GlyphCaption,2*solar::count> captions;
    const auto used=scene.captions(preview,captions);
    check(used>0,"missing preview annotations");
    for (auto& label : std::span(captions).first(used)) {
        if (label.ascii.size()<=1) continue;
        auto point=preview.toWorld({label.baseline.x+2,label.baseline.y-2});
        const auto id=scene.pick(point);
        check(id>=0 && body(id).label==label.ascii,"preview label and hit rectangle disagree");
    }
    scene.annotationScale(1);
    p.orbitLines=false; p.bodyLabels=false; scene.update(p,66s); scene.sample(66s);
    scene.tile(canvas,next);
    check(std::ranges::count(next.ink,0x50657bu)==0,"orbit toggle");
    check(std::ranges::count(baseline.cells,glyphId('N'))>0 && std::ranges::count(next.cells,glyphId('N'))==0,"labels toggle");
    for (int id=0;id<count;++id) {
        p.focusBody=id; p.logDistance=closeZoom(id);
        SolarExplorer close(p); close.world=world; close.sample(0s);
        check(close.pick(center)==id,"close-up selection");
        close.tile(canvas,next);
        check(std::ranges::count_if(next.ink,[](auto c){ return c!=0; })>250,"missing resolved surface");
        if (id==saturn) {
            const auto radius=1080/(2*std::tan(24*std::numbers::pi/180))/7;
            check(close.pick({center.x+1.6*radius,center.y})==saturn,"resolved ring outside Saturn");
        }
    }
    p.epochDay=4; p.daysPerSecond=.25;
    scene.update(p,70s); scene.sample(74s);
    check(scene.simulationDay()==5,"epoch and rate");
    p.daysPerSecond=0; scene.update(p,74s); scene.sample(80s);
    check(scene.simulationDay()==5,"rate change shifts orbit");
    scene.world={{0,0},{900,1600}};
    check(scene.overviewZoom()>systemZoom+.2,"portrait overview must fit outer orbit horizontally");

    auto solarClose=defaults();
    solarClose.focusBody=sun;
    solarClose.logDistance=std::log10(1.65*body(sun).radiusKm);
    solarClose.yaw=179.;
    SolarExplorer dragScene(solarClose);
    dragScene.world=world;
    Navigation drag{sun,solarClose.logDistance,solarClose.yaw,solarClose.pitch,1.};
    for (int step=0;step<12;++step) {
        const auto instant=step*8ms;
        drag.drag({-4,2});
        dragScene.steer(drag,instant);
        dragScene.sample(instant);
        const auto rendered=dragScene.picking();
        constexpr double rad=std::numbers::pi/180.;
        const auto direction=rendered.camera.forward;
        const auto yaw=std::atan2(-direction.x,direction.z)/rad;
        const auto pitch=std::asin(-direction.y)/rad;
        check(std::abs(std::remainder(yaw-drag.yaw,360.))<1e-4 &&
              std::abs(pitch-drag.pitch)<1e-4,"rapid desktop drag lagged behind its Sun orbit");
        check(rendered.pick(center)==sun,"Sun moved off the orbit pivot");
    }
    check(!dragScene.animated(96ms),"desktop drag kept moving after release with a paused clock");
    drag.wheel(.5);
    dragScene.steer(drag,96ms);
    check(!dragScene.animated(96ms),"wheel zoomed past the Sun's minimum distance");
    drag.wheel(-.5);
    dragScene.steer(drag,96ms);
    dragScene.sample(300ms);
    const auto sunDisc=dragScene.picking().bodies[sun];
    check(std::abs(sunDisc.depth-std::pow(10.,drag.zoom))<1. && !dragScene.animated(300ms),
          "fine Sun zoom did not reach its target");

    auto racing=defaults();
    racing.daysPerSecond=11.;
    SolarExplorer flight(racing);
    flight.world=world;
    flight.sample(1s);
    racing.focusBody=jupiter; racing.logDistance=closeZoom(jupiter);
    flight.update(racing,1s);
    flight.sample(1s);
    check(flight.pick(center)==earth,"moving target caused a jump at flight start");
    flight.sample(2s);
    flight.tile(canvas,baseline);
    racing.focusBody=saturn; racing.logDistance=closeZoom(saturn);
    flight.update(racing,2s);
    flight.sample(2s);
    flight.tile(canvas,next);
    check(baseline.cells==next.cells && baseline.ink==next.ink,"retarget changed the same-time camera pose");
    flight.sample(6s);
    check(flight.pick(center)==saturn && flight.simulationDay()==66.,"target not tracked at accelerated time");

    racing.focusBody=sun; racing.logDistance=closeZoom(sun);
    flight.update(racing,6s);
    Navigation steer{sun,racing.logDistance,racing.yaw,racing.pitch,1.};
    for (int step=0;step<5;++step) {
        steer.drag({3,1});
        steer.wheel(-.5);
        flight.steer(steer,6500ms+step*375ms);
    }
    flight.sample(9s);
    check(flight.pick(center)==sun &&
          std::abs(flight.picking().bodies[sun].depth-std::pow(10.,steer.zoom))<20.,
          "desktop orbit and zoom restarted the Sun focus flight");
    std::cout<<"Kepler hierarchy, precision, Earth/Moon, outer planets, flight, rings, toggles and offset tiles passed.\n";
} catch (const std::exception& error) { std::cerr<<error.what()<<'\n'; return 1; }
