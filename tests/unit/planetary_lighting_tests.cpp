#include "rendering/planetary_material.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace paper;
using namespace paper::solar;

namespace {
void check(bool condition,const char* message) { if (!condition) throw std::runtime_error(message); }

void rotations() {
    for (double day : {-36525.,.1,4235.,36525.}) {
        const auto p=positions(day);
        for (int id=0;id<count;++id) {
            const auto a=orientation(id,day,p);
            check(std::abs(a.prime.length()-1)<1e-7 && std::abs(a.north.length()-1)<1e-7 &&
                  std::abs(a.prime.dot(a.north))<1e-7,"body basis is not orthonormal");
        }
        const auto locked=orientation(moon,day,p);
        const auto local=locked.local(p[earth]-p[moon]);
        check(std::abs(local.z)<.01 && local.x>0,"Moon far side turned toward Earth");
    }
    const auto p=positions(0);
    for (int id : {venus,uranus,jupiter,saturn}) {
        const auto start=orientation(id,0,p);
        const auto after=orientation(id,.03,p);
        const double direction=after.prime.dot(start.east);
        check((id==venus || id==uranus) ? direction<0 : direction>0,"wrong rotation direction");
        if (id==uranus) check(std::abs(start.north.y)<.2,"Uranus orientation");
    }
    const double period=360./870.536;
    check((orientation(jupiter,0,p).prime-orientation(jupiter,period,p).prime).length()<1e-6,
          "Jupiter rotational period");
}
void sunlightAndEclipses() {
    const auto p=positions(0);
    const auto l=sunlight(p,earth);
    const auto far=sunlight(p,neptune);
    const double scale=(p[sun]-p[earth]).length()/(p[sun]-p[neptune]).length();
    check(l.direction.dot(p[sun]-p[earth])>0 && std::abs(l.direction.length()-1)<1e-12,"sun direction");
    check(std::abs(far.irradiance/l.irradiance-scale*scale)<1e-12 && far.exposure>.4,
          "irradiance or exposure compensation");
    check(diffuse(-.001,0.)==0. && diffuse(-.01,.04)>0. && diffuse(.7,0.)==.7,"terminator");

    Positions eclipse{};
    eclipse[earth]={-150000000,0,0};
    eclipse[moon]=eclipse[earth]+Vec{365000,0,0};
    auto total=sunlight(eclipse,earth);
    check(total.count==1 && visibility(total,{1,0,0})==0.,"total solar eclipse");
    check(visibility(total,{0,0,1})>=.99,"off-axis patch in shadow");
    eclipse[moon]=eclipse[earth]+Vec{401000,0,0};
    const auto annular=sunlight(eclipse,earth);
    const auto annulus=visibility(annular,{1,0,0});
    check(annulus>.01 && annulus<.3,"annular solar eclipse");
    eclipse[moon]=eclipse[earth]-Vec{370000,0,0};
    auto lunar=sunlight(eclipse,moon);
    check(visibility(lunar,{1,0,0})==0.,"Earth did not eclipse sunlight at the Moon");
    check(sunlight(eclipse,earth).count==0,"body behind the target shadowed Earth");
    const auto partially=visibleSun({1,0,0},.01,{1000,13,0},11.);
    check(partially>0. && partially<1.,"finite penumbra");
}
void rings() {
    const Vec pole{0,1,0}, rays[]={Vec{0,-1,0},Vec{0,1,0}};
    for (const auto ray : rays) {
        const auto hit=ringHit({1.8,-2*ray.y,0},ray,pole);
        check(hit && hit->distance==2 && hit->radius==1.8,"ring plane from either side");
        check(!ringHit({1.8,2*ray.y,0},ray,pole),"ring behind eye");
    }
    check(!ringHit({1.8,2,0},{0,0,1},pole),"parallel intersection");
    check(ringBand(2.06,.004).opacity==0. && ringBand(1.84,.004).opacity>.6 &&
          ringBand(2.13,.004).opacity>.5,"Cassini gap and opaque bands");
    check(ringBand(2.06,.09).opacity>0.,"ring footprint does not filter gaps");
    const Vec towardsSun{.954,.3,0};
    const auto shadow=ringTransmission({std::sqrt(.91),-.3,0},pole,towardsSun,.0005);
    check(shadow<.4 && ringTransmission({std::sqrt(.91),.3,0},pole,towardsSun,.0005)==1.,
          "ring did not shade the appropriate Saturn hemisphere");
    check(visibleSun(towardsSun,.0005,{-1.8,0,0},1.)==1. &&
          visibleSun(towardsSun,.0005,{1.8,0,0},1.)==0.,"Saturn shadow on rings");
}
void materials() {
    const SurfaceNoise noise(42);
    const AsciiRamp ramp(L" .:-=+*#%@");
    for (int id : {mercury,venus,moon,mars,jupiter,saturn,uranus,neptune}) {
        const auto day=planetSurface(id,noise,ramp,{1,0,0},.9,1,1,120,1.,1.);
        const auto night=planetSurface(id,noise,ramp,{1,0,0},-.9,1,1,120,1.,1.);
        check(day.level>night.level && day.ink!=night.ink && night.ink!=0,"planet phase or star occlusion");
    }
    const Vec spot{std::sqrt(1.-.375*.375),-.375,0};
    const auto red=planetSurface(jupiter,noise,ramp,spot,1,1,1,200,1,1);
    const auto other=planetSurface(jupiter,noise,ramp,{-spot.x,spot.y,0},1,1,1,200,1,1);
    check(red.ink!=other.ink && ((red.ink>>8)&255)+16<((other.ink>>8)&255),"Great Red Spot");
    auto solarInk=[&](double phase,double shadow) {
        return planetSurface(sun,noise,ramp,{1,0,0},phase,1,1,120,1.,shadow).ink;
    };
    check(solarInk(-1,0)==solarInk(1,1),"Sun emission depends on illumination");
}
}

int main() try {
    rotations(); sunlightAndEclipses(); rings(); materials();
    std::cout<<"Pole and rotation, physical phases, annular/partial/total shadows, mutual ring shadows and materials passed.\n";
} catch (const std::exception& error) { std::cerr<<error.what()<<'\n'; return 1; }
