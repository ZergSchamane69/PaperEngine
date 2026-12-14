#include "rendering/earth_night.hpp"
#include "rendering/earth_material.hpp"
#include "explorer/solar_system.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace paper;
namespace {
constexpr double rad = std::numbers::pi/180;
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }

// An independent construction of a fixed geographic site's equatorial normal.
universe::Vector site(double longitude, double latitude, double day) {
    const double a=longitude*rad+earth::greenwichRadians(day), b=latitude*rad;
    return {float(std::cos(b)*std::sin(a)), float(std::sin(b)), float(-std::cos(b)*std::cos(a))};
}
universe::Vector sunlight(double day) {
    const auto positions=solar::positions(day);
    const auto v=positions[solar::sun]-positions[solar::earth];
    const double r=v.length();
    return earth::equatorial({float(v.x/r),float(v.y/r),float(v.z/r)});
}
void geography() {
    using earth::nightRadiance;
    for (auto [lon,lat] : std::array<std::array<double,2>,9>{{
        {2.35,48.86},{-.12,51.51},{-74.,40.72},{139.69,35.69},{126.98,37.57},
        {77.21,28.61},{121.47,31.23},{31.24,30.04},{-46.63,-23.55}}})
        require(nightRadiance(lon,lat,0)>.33,"known city missing or map flipped");
    for (auto [lon,lat] : std::array<std::array<double,2>,3>{{{-38.,35.},{-148.,-12.},{14.,23.}}})
        require(nightRadiance(lon,lat,2)<.018,"open water or Sahara too bright");
    for (double lat : {-90.,-44.,0.,78.,90.}) {
        require(std::abs(nightRadiance(-180,lat,2.4)-nightRadiance(180,lat,2.4))<1e-9,"date line seam");
        require(std::isfinite(nightRadiance(34,lat,50)),"polar sample");
    }
    const auto a=nightRadiance(2.35,48.86,2), b=nightRadiance(2.35,48.86,3);
    require(std::abs(nightRadiance(2.35,48.86,2.4)-std::lerp(a,b,.4))<1e-12,"LOD transition");
}
void clockAndLight() {
    const auto sun=sunlight(0);
    const double subsolarLat=std::asin(sun.y)/rad;
    const double subsolarLon=std::remainder((std::atan2(sun.x,-sun.z)-earth::greenwichRadians(0))/rad,360.);
    require(std::abs(subsolarLon)<2 && std::abs(subsolarLat+23)<1,"J2000 subsolar point");
    require(sunlight(172).y>.38 && std::abs(sunlight(79).y)<.03,"season does not follow orbit");
    const auto parisDay=universe::dot(site(2.35,48.86,0),sun);
    const auto parisNight=universe::dot(site(2.35,48.86,.5),sunlight(.5));
    require(parisDay>.28 && parisNight<-.8,"Greenwich rotation and Paris sunrise");
    const double threshold=std::sin(12*rad);
    require(earth::nightFactor(0,threshold)==0 && earth::nightFactor(-threshold,threshold)==1 &&
            std::abs(earth::nightFactor(-threshold*.5,threshold)-.5)<1e-10,"twilight endpoints");
    for (int i=1;i<=100;++i) {
        const auto a=earth::nightFactor(-threshold*(i-1)/100.,threshold);
        const auto b=earth::nightFactor(-threshold*i/100.,threshold);
        require(b>=a && b-a<.016,"discontinuous twilight");
    }
}
void material() {
    SurfaceNoise noise(42);
    AsciiRamp ramp(L" .:-=+*#%@");
    auto paris = [&](double day,double cloudShift,double strength,double occlusion,universe::Vector light) {
        const auto n=site(2.35,48.86,day);
        const auto spin=-earth::greenwichRadians(day);
        const EarthLighting state{light,std::sin(spin),std::cos(spin),std::sin(spin+cloudShift),
            std::cos(spin+cloudShift),.85,.12,.06,1.,strength,std::sin(12*rad),occlusion,0.};
        return earthSample(noise,ramp,state,{n,1.},{-n.x,-n.y,-n.z});
    };
    const auto noon=paris(0,0,1,0,sunlight(0)), noonOff=paris(0,0,0,0,sunlight(0));
    require(noon.ink==noonOff.ink && noon.level==noonOff.level,"daytime emission");
    const auto night=paris(.5,0,1,0,sunlight(.5)), nightOff=paris(.5,0,0,0,sunlight(.5));
    require((night.ink>>16)>(nightOff.ink>>16)+120 && night.level>nightOff.level,"missing night emission");
    bool attenuated=false;
    for (int step=0;step<48;++step) {
        const auto clear=paris(.5,step*.14,1,0,sunlight(.5));
        const auto covered=paris(.5,step*.14,1,1,sunlight(.5));
        attenuated |= (clear.ink>>16)>(covered.ink>>16)+8 && (covered.ink>>16)>(nightOff.ink>>16);
    }
    require(attenuated,"cloud mask does not partially attenuate cities");
    for (double day : {.3,100.,-24000.25}) {
        auto n=site(2.35,48.86,day);
        const auto sample=paris(day,0,1,0,{-n.x,-n.y,-n.z});
        require(std::abs(int(sample.ink>>16)-int(night.ink>>16))<=1,"city slipped in body frame");
    }
}
}
int main() try {
    geography();
    clockAndLight();
    material();
    std::cout<<"VIIRS geography, filtering, seasonal light, twilight, rotation and clouds passed.\n";
} catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
