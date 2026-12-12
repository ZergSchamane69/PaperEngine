#include "planetary_lighting.hpp"
#include "earth_night.hpp"
#include <algorithm>
#include <numbers>

namespace paper::solar {
namespace {
constexpr double rad=std::numbers::pi/180., au=149597870.7;
struct Spin { double ra,dec,prime,rate; };
// NAIF pck00011, mean pole and linear J2000 prime meridian terms.
constexpr Spin rotation[count]{
    {286.13,63.87,84.176,14.18440},
    {281.0103,61.4155,329.5988,6.1385108},
    {272.76,67.16,160.20,-1.4813688},
    {0,90,0,0},
    {269.9949,66.5392,0,0},
    {317.269202,54.432516,176.049863,350.891982443297},
    {268.056595,64.495303,284.95,870.5360000},
    {40.589,83.537,38.90,810.7939024},
    {257.311,-15.175,203.81,-501.1600928},
    {299.36,43.46,249.978,541.1397757},
};
Vec world(Vec equatorial) {
    constexpr double c=.91748206, s=.39777716;
    return {equatorial.x,c*equatorial.z-s*equatorial.y,c*equatorial.y+s*equatorial.z};
}
// World stores ecliptic axes as (X, Z, Y), so a right-handed cross has reversed components.
Vec cross(Vec a,Vec b) {
    return {a.z*b.y-a.y*b.z,a.x*b.z-a.z*b.x,a.y*b.x-a.x*b.y};
}
double overlap(double a,double b,double d) {
    if (d>=a+b) return 0.;
    if (d<=std::abs(a-b)) {
        const double inner=std::min(a,b);
        return std::numbers::pi*inner*inner;
    }
    const auto sector=[](double r,double s,double sep) {
        return r*r*std::acos(std::clamp((sep*sep+r*r-s*s)/(2*sep*r),-1.,1.));
    };
    const double area=std::max(0.,(-d+a+b)*(d+a-b)*(d-a+b)*(d+a+b));
    return sector(a,b,d)+sector(b,a,d)-.5*std::sqrt(area);
}
}

std::optional<double> rotationPeriodHours(int id) {
    const auto rate=std::abs(rotation[id].rate);
    if (rate==0.) return {};
    return 360.*24./rate;
}

Orientation orientation(int id,double day,const Positions& positions) {
    const auto& spin=rotation[id];
    const double ra=spin.ra*rad, dec=spin.dec*rad;
    const auto pole=world({std::cos(dec)*std::cos(ra),std::cos(dec)*std::sin(ra),std::sin(dec)});
    auto prime=world({-std::sin(ra),std::cos(ra),0});
    if (id==moon) {
        const auto toEarth=positions[earth]-positions[moon];
        const auto plane=toEarth-pole*toEarth.dot(pole);
        if (const double distance=plane.length(); distance>0.) prime=plane*(1/distance);
    } else {
        const auto ninety=cross(pole,prime);
        const double w=id==earth ? paper::earth::greenwichRadians(day)-std::numbers::pi/2
                                 : std::remainder(spin.prime+spin.rate*day,360.)*rad;
        prime=prime*std::cos(w)+ninety*std::sin(w);
    }
    return {prime,pole,cross(pole,prime)};
}

Sunlight sunlight(const Positions& positions,int receiver,double extent) {
    Sunlight result{};
    if (receiver==sun) return result;
    const Vec toSun=positions[sun]-positions[receiver];
    const double distance=toSun.length();
    if (distance<=body(sun).radiusKm) return result;
    result.direction=toSun*(1/distance);
    result.angularRadius=std::asin(body(sun).radiusKm/distance);
    result.irradiance=1361.*(au/distance)*(au/distance);
    // Tone-map the physical irradiance for a single-body presentation in the wallpaper.
    result.exposure=std::clamp(std::pow(result.irradiance/1361.,.074),.48,1.23);
    const double radius=body(receiver).radiusKm, radiusInv=1/radius;
    const double spread=body(sun).radiusKm/(distance-std::min(extent*radius,distance*.5));
    for (int id=1;id<solar::count;++id) {
        if (id==receiver) continue;
        const auto delta=positions[id]-positions[receiver];
        const double along=delta.dot(result.direction);
        if (along<=0 || along>=distance) continue;
        const double r=body(id).radiusKm;
        const double penumbra=r+extent*radius+(along+extent*radius)*spread;
        if ((delta-result.direction*along).dot(delta-result.direction*along)<=penumbra*penumbra)
            result.occluders[result.count++]={delta*radiusInv,r*radiusInv};
    }
    return result;
}

double visibleSun(Vec direction,double angularRadius,Vec toOccluder,double radius) {
    const double along=direction.dot(toOccluder);
    if (along<=0 || radius<=0) return 1.;
    const double distance=toOccluder.length();
    if (distance<=radius) return 0.;
    const double b=std::asin(radius/distance);
    const double angularSeparation=std::atan2((toOccluder-direction*along).length(),along);
    if (angularRadius<=0.) return angularSeparation<b ? 0. : 1.;
    return std::clamp(1.-overlap(angularRadius,b,angularSeparation)/
                           (std::numbers::pi*angularRadius*angularRadius),0.,1.);
}
double visibility(const Sunlight& light,Vec localPoint) {
    double visible=1.;
    for (size_t i=0;i<light.count;++i) {
        const auto& o=light.occluders[i];
        visible=std::min(visible,visibleSun(light.direction,light.angularRadius,o.center-localPoint,o.radius));
    }
    return visible;
}
double diffuse(double incidence,double twilightWidth) {
    // Lambert incidence with optional narrow twilight scattering around the geometric terminator.
    return std::clamp((incidence+twilightWidth)/(1+twilightWidth),0.,1.);
}
}
