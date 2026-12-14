#include "engine/universe.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace paper;
using namespace paper::universe;
static void check(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}

int main() try {
    const WorldBox world{{-1096.53,-577.93},{4204.59,1314.38}};
    const Point cell{125.5*cellWidth,25.5*cellHeight};
    for (const auto angle : {0.,.9,2.6,-1.2}) {
        for (const auto fov : {36.,48.,66.}) {
            const auto camera = orbit(world,.49,fov,3.8,angle);
            const auto direction = ray(camera,cell);
            const auto hit = sphereHit(camera.eye,direction,{},1);
            check(hit.has_value(),"expected central cell to hit");
            const auto pixel = project(camera,hit->normal);
            check(pixel && std::abs(pixel->x-cell.x)<.01*cellWidth &&
                  std::abs(pixel->y-cell.y)<.01*cellHeight,"cell-ray-sphere round trip");
            check(std::abs(dot(camera.right,camera.up))<1e-5 &&
                  std::abs(dot(camera.forward,camera.up))<1e-5 &&
                  std::abs(dot(camera.right,camera.forward))<1e-5 &&
                  std::abs(dot(camera.forward,camera.forward)-1)<1e-5,"camera basis");
            const auto center = sphereHit(camera.eye,camera.forward,{},1);
            check(center && std::abs(center->distance-2.8)<1e-5,"central distance");
            check(!sphereHit(camera.eye,ray(camera,world.first),{},1),"far corner should miss");
        }
    }
    const auto vertical = lookAt({1,2,3},{1,3,3},{-18,-10},100);
    const auto center = sphereHit(vertical.eye,vertical.forward,{1,5,3},1);
    check(center && std::abs(center->distance-2)<1e-6 && center->normal.y<-.999,"shifted sphere");
    const auto inside = sphereHit({1,5,3},vertical.forward,{1,5,3},1);
    check(inside && std::abs(inside->distance-1)<1e-6,"inside ray must exit forward");
    check(!sphereHit({1,8,3},vertical.forward,{1,5,3},1),"behind-ray sphere");
    check(!project(vertical,{1,1,3}) && !project(vertical,{1,2.01f,3}) &&
          !project(vertical,{1,83,3}),"depth clipping");
    const auto tangent = sphereHit({1,0,-5},{0,0,1},{},1);
    check(tangent && std::abs(tangent->distance-5)<1e-6,"tangent distance");
    const auto moved = lookAt({1,0,0},{1,0,1},{0,0},100);
    const auto nearStar = project(moved,{0,0,24}), farStar = project(moved,{0,0,64});
    check(nearStar && farStar && std::abs(nearStar->x+100./24)<1e-6 &&
          std::abs(farStar->x+100./64)<1e-6,"near stars should show greater parallax");
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
