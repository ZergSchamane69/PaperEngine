#include "explorer/solar_interaction.hpp"
#include <iostream>
#include <stdexcept>

using namespace paper;
namespace {
void require(bool ok,const char* why) { if (!ok) throw std::runtime_error(why); }
}
int main() try {
    using namespace solar;
    PickingFrame frame;
    frame.camera=universe::lookAt({},{0,0,1},{0,0},240);
    const double earthRadius=body(earth).radiusKm;
    const double jupiterRadius=body(jupiter).radiusKm;
    frame.bodies[earth]={{0,0},{},{0,0,float(-300000/earthRadius)},{},300000,12,30,true,false};
    frame.bodies[jupiter]={{0,0},{},{0,0,float(-320000/jupiterRadius)},{},320000,50,70,true,false};
    require(frame.pick({0,0})==jupiter,"first surface must win even with more distant centre");
    frame.bodies[jupiter].visible=false;
    frame.bodies[moon]={{0,0},{},{},{},400000,1,1,true,true};
    require(frame.pick({0,0})==earth,"tiny hidden body must not win");
    frame.bodies[mercury]={{2,0},{},{},{},200000,1,1,true,true};
    require(frame.pick({0,0})==mercury,"foreground marker wins despite a nearer screen-space hidden marker");
    frame.bodies[mercury].visible=false;
    require(frame.pick({16,0})==moon && frame.pick({150,150})==-1,"marker tolerance leaks to empty space");

    frame.bodies={};
    const double saturnRadius=body(saturn).radiusKm;
    frame.bodies[saturn]={{0,0},{},{0,0,-7},{0,0,1},7*saturnRadius,240./7,100,true,false};
    require(frame.pick({1.8*240/7,0})==saturn,"Saturn's visible rings are selectable");
    require(frame.pick({2.6*240/7,0})==-1,"empty space beyond the rings");

    const Projection portrait{{-1440,-900,0,1660},{1.,0.,0.}};
    const Projection lg{{1920,-1080,5760,1080},{1.73,15.,-38.,1.85}};
    for (const auto& viewport : {portrait,lg}) {
        const Point wanted{25,25};
        const auto native=viewport.toNative(wanted);
        const auto result=viewport.toWorld(native);
        require(std::hypot(result.x-wanted.x,result.y-wanted.y)<1e-10,"monitor projection round trip");
    }

    PointerDrag drag;
    const Point threshold{4,4};
    drag.begin({1918,100});
    require(!drag.move({1920,101},threshold) && drag.click({1920,101},threshold),"jitter counted as drag");
    const auto first=drag.move({1924,101},threshold);
    const auto across=drag.move({1929,102},threshold);
    require(first && across && first->x==6 && across->x==5 && !drag.click({1929,102},threshold),
            "drag lost its screen-space origin at the monitor edge");
    drag.cancel();
    require(!drag.move({1940,110},threshold),"drag survived lost capture");

    Navigation camera{saturn,closeZoom(saturn),178.,82.,1.};
    camera.target(jupiter,false,systemZoom);
    require(camera.focus==jupiter && camera.zoom==closeZoom(jupiter) && camera.yaw==178.,
            "focus from Saturn to Jupiter changed orientation");
    const double zoom=camera.zoom;
    camera.wheel(-.5);
    require(std::abs(camera.zoom-zoom-.09)<1e-9,"high-resolution scroll lost a partial detent");
    camera.drag({-50,30});
    require(camera.pitch==85 && camera.yaw<0,"orbit angle bounds");
    for (const int destination : {galactic::andromeda,galactic::localGroup}) {
        camera.target(galactic::pickId(destination),false,systemZoom);
        camera.returnToEarth();
        require(camera.focus==earth && camera.zoom==closeZoom(earth) && camera.yaw==0. && camera.pitch==18.,
                "return from a galactic target changed the Earth camera");
    }
    std::cout<<"Visible-depth selection, rings, marker tolerance, projection and cross-monitor gestures passed.\n";
} catch (const std::exception& error) { std::cerr<<error.what()<<'\n'; return 1; }

