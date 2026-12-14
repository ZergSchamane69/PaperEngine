#include "explorer/satellites.hpp"
#include "explorer/solar_interaction.hpp"
#include "explorer/astronomical_time.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace paper;
namespace {
void require(bool ok,const char* why) {if(!ok) throw std::runtime_error(why);}
void vector(const solar::Vec& got, solar::Vec wanted,double tolerance) {
    const auto error=(got-wanted).length();
    if(error>tolerance || !std::isfinite(error)) throw std::runtime_error("Vector error "+std::to_string(error));
}
void vallado() {
    sat::Elements e;
    e.norad=5;e.name="Vanguard";e.epoch=*astro::fromCivil({2000,6,27,18,50,19.733568});
    e.motion=10.82419157;e.inclination=34.2682;e.node=348.7242;e.eccentricity=.1859667;
    e.perigee=331.7664;e.anomaly=19.3264;e.drag=.28098e-4;e.dot=.00000023;
    auto s=sat::initialize(e);
    auto utc=astro::rotationDay(e.epoch);
    auto a=sat::propagate(s,utc+.25).value();
    vector(a.km,{-7154.03120202,-3783.17682504,-3536.19412294},.00001);
    vector(a.kmPerSecond,{4.741887409,-4.151817765,-2.093935425},1e-8);
    vector(sat::propagate(s,utc)->km,{7022.46529266,-1400.08296755,.03995155},.00001);
    e.norad=8195;e.name="Molniya";e.epoch=*astro::fromCivil({2006,6,25,7,58,18.143616});
    e.motion=2.00491383;e.inclination=64.1586;e.node=279.0717;e.eccentricity=.6877146;
    e.perigee=264.7651;e.anomaly=20.2257;e.drag=.11873e-3;e.dot=.00000099;
    s=sat::initialize(e);utc=astro::rotationDay(e.epoch);
    a=sat::propagate(s,utc+7200./86400.).value();
    vector(a.km,{15223.91713658,-17852.95881713,25280.39558224},.00001);
    vector(a.kmPerSecond,{1.079041732,.875187372,2.485682813},1e-8);
    vector(sat::propagate(s,utc)->km,{2349.89483350,-14785.93811562,.02119378},.00001);
    require(!sat::propagate(s,utc-14.001) && !sat::propagate(s,utc+14.001),"prognosis limits");
    e.norad=28872;e.name="Minotaur";e.epoch=*astro::fromCivil({2005,11,29,0,28,58.939104});
    e.motion=16.46015938;e.inclination=96.4736;e.node=157.9986;e.eccentricity=.0303955;
    e.perigee=244.0492;e.anomaly=110.6523;e.drag=.24476e-3;e.dot=.25992681;
    s=sat::initialize(e);utc=astro::rotationDay(e.epoch);
    require(sat::propagate(s,utc).has_value() && !sat::propagate(s,utc+55./1440.),"SGP4 decay status");
}
void station(const char* path) {
    std::ifstream in(path);std::string csv((std::istreambuf_iterator<char>(in)),{});
    const auto s=sat::parse(csv,sat::Family::stations).at(0);
    require(s.elements.norad==25544 && s.elements.designator=="1998-067A","ISS identity");
    auto day=s.elements.epoch+30./1440.;
    const auto v=sat::propagate(s,astro::rotationDay(day)).value();
    vector(v.km,{3494.44701362,-3346.90974097,4756.77807367},.00002);
    vector(v.kmPerSecond,{6.531964017,2.989164141,-2.684693871},3e-8);
    sat::Axes axes(day);
    require(axes.bulletin,"IERS coverage");
    vector(axes.world(v.km),{3486.74803265,5695.55051006,-1201.33048390},.0001);
    auto geo=sat::geographic(axes.fixed(v.km));
    require(std::abs(geo.latitude-44.69153089)<1e-6 && std::abs(geo.longitude-84.27100306)<1e-6 &&
            std::abs(geo.heightKm-417.6685333)<.00002,"Astropy WGS84 reference");
    require(!sat::Axes(0).bulletin,"orientation fallback");
    for(std::string bad:{csv.substr(0,40),std::string("<html/>"),csv+"invalid",std::string(sat::byteLimit+1,'x')}) {
        bool rejected=false;try{(void)sat::parse(bad,sat::Family::stations);}catch(...){rejected=true;}
        require(rejected,"malformed response accepted");
    }
    require(sat::occulted({0,0,20000},{0,0,-6800}) && !sat::occulted({0,0,20000},{0,0,6800}),"Earth occultation");
    require(!sat::includes(sat::Group::iss,sat::Family::gps) && sat::includes(sat::Group::navigation,sat::Family::galileo),"group filtering");
}
}
int main(int argc,char** argv) {
    try {if(argc!=2) return 2; vallado();station(argv[1]);std::cout<<"Near-Earth, deep-space, ISS frames and catalog checks passed.\n";}
    catch(const std::exception& e){std::cerr<<e.what();return 1;}
}
