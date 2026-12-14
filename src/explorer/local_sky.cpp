#include "local_sky.hpp"
#include "astronomical_time.hpp"
#include "ephemerides.hpp"
#include <numbers>

namespace paper::astro {
namespace {
constexpr double radians=std::numbers::pi/180.;
constexpr double obliquity=84381.448/3600.*radians;
HorizonAxes terrestrialAxes(ObserverSite site) {
    const double lat=site.latitude*radians, lon=site.longitude*radians;
    const double sl=std::sin(lat), cl=std::cos(lat), so=std::sin(lon), co=std::cos(lon);
    return {{-so,co,0.},{-sl*co,-sl*so,cl},{cl*co,cl*so,sl}};
}
Rotation rotationAt(double day) {
    return celestialToTerrestrial({terrestrialDay(day),rotationDay(day),0.,0.,0.,0.});
}
}

Horizontal HorizonAxes::horizontal(solar::Vec direction) const {
    const double e=direction.dot(east), n=direction.dot(north);
    const double azimuth=std::atan2(e,n);
    return {azimuth<0. ? azimuth+2*std::numbers::pi : azimuth,std::atan2(direction.dot(zenith),std::hypot(e,n))};
}
HorizonAxes horizonAxes(ObserverSite site,double day) {
    const auto [e,n,z]=terrestrialAxes(site);
    const auto rotation=rotationAt(day);
    const auto scene=[&](solar::Vec v) {
        const auto q=rotation[0]*v.x+rotation[1]*v.y+rotation[2]*v.z;
        return solar::Vec{q.x,q.z*std::cos(obliquity)-q.y*std::sin(obliquity),
            q.y*std::cos(obliquity)+q.z*std::sin(obliquity)};
    };
    return {scene(e),scene(n),scene(z)};
}
bool validSite(ObserverSite site) {
    return std::abs(site.latitude)<=90. && std::abs(site.longitude)<=180.;
}

bool localSkyUsesJpl(double day) {
    // Reserve room at the start of the dataset for reception light time to Neptune.
    return solar::orbitSource(day)==solar::OrbitSource::horizons &&
           solar::orbitSource(day-.2)==solar::OrbitSource::horizons;
}

LocalSky localSky(ObserverSite site,double day) {
    const auto axes=terrestrialAxes(site);
    const auto up=axes.zenith;
    constexpr double flattening=1./298.257223563, eccentricity=flattening*(2.-flattening);
    const double radius=EclipseIllumination::equatorialRadiusKm/std::sqrt(1.-eccentricity*up.z*up.z);
    const solar::Vec observer{radius*up.x,radius*up.y,radius*(1.-eccentricity)*up.z};
    const auto rotation=rotationAt(day);
    const bool jpl=localSkyUsesJpl(day);
    const auto positions=jpl ? solar::Positions{} : solar::keplerPositions(day);
    const auto beta=axes.east*(7.292115e-5*std::cos(site.latitude*radians)*radius/299792.458);
    LocalSky sky{};
    for (int id=0;id<solar::count;++id) {
        if (id==solar::earth) continue;
        const auto relative=positions[id]-positions[solar::earth];
        const auto equatorial=jpl ? apparentFromEarth(id,day) :
            solar::Vec{relative.x,relative.z*std::cos(obliquity)-relative.y*std::sin(obliquity),
                relative.z*std::sin(obliquity)+relative.y*std::cos(obliquity)};
        const auto delta=solar::Vec{rotation[0].dot(equatorial),rotation[1].dot(equatorial),rotation[2].dot(equatorial)}-observer;
        const auto n=delta*(1./delta.length());
        const auto apparent=n+beta-n*n.dot(beta);
        sky[id]=axes.horizontal(apparent);
    }
    return sky;
}
}
