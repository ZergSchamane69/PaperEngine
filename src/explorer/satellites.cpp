#include "satellites.hpp"
#include "astronomical_time.hpp"
#include <SGP4.h>
#include <erfa.h>
#include <erfam.h>
#include <algorithm>
#include <numbers>
#include <stdexcept>

namespace paper::sat {
constexpr double rad=std::numbers::pi/180.;
struct Orbit { elsetrec record{}; double epochUtc{}; };
size_t storageBudget(Group group) {
    if(group==Group::off) return 0;
    const size_t count=group==Group::iss ? 1 : group==Group::all ? limit : group==Group::navigation ? 80 : 40;
    // Catalogue, SGP4 record, strings, projected states and multiple in-flight picking snapshots.
    return count*(sizeof(Orbit)+sizeof(Satellite)+512) + 32*1024;
}
Satellite initialize(Elements e) {
    const auto angle=[](double a){return a>=0 && a<=360.;};
    if (e.norad<1 || e.norad>999999999 || e.name.empty() || e.name.size()>96 || e.designator.size()>32 ||
        !std::isfinite(e.epoch) || !(e.motion>0 && e.motion<=20) ||
        !(e.eccentricity>=0 && e.eccentricity<1) || !(e.inclination>=0 && e.inclination<=180) ||
        !angle(e.node) || !angle(e.perigee) || !angle(e.anomaly) ||
        !std::isfinite(e.drag) || !std::isfinite(e.dot) || !std::isfinite(e.ddot))
        throw std::invalid_argument("Invalid GP orbital elements");
    auto orbit=std::make_shared<Orbit>();
    orbit->epochUtc=astro::rotationDay(e.epoch);
    constexpr double motionUnit=2*std::numbers::pi/1440.;
    // The historical five-character label is unused by SGP4. Keep the full ID in Elements.
    const auto ok=SGP4Funcs::sgp4init(wgs72,'i',"",orbit->epochUtc+18263.5,e.drag,
        e.dot*motionUnit/1440.,e.ddot*motionUnit/(1440.*1440.),e.eccentricity,
        e.perigee*rad,e.inclination*rad,e.anomaly*rad,e.motion*motionUnit,e.node*rad,orbit->record);
    if (!ok || orbit->record.error) throw std::invalid_argument("SGP4 initialization failed");
    return {std::move(e),std::move(orbit)};
}
std::optional<Temestate> propagate(const Satellite& sat,double utcDay) {
    const double age=utcDay-sat.orbit->epochUtc;
    if (!std::isfinite(age) || std::abs(age)>14.) return {};
    auto record=sat.orbit->record; // Deep-space resonances mutate the Vallado record.
    double r[3]{},v[3]{};
    if (!SGP4Funcs::sgp4(record,age*1440.,r,v) || record.error) return {};
    for(int i=0;i<3;++i) if (!std::isfinite(r[i]) || !std::isfinite(v[i])) return {};
    return Temestate{{r[0],r[1],r[2]},{v[0],v[1],v[2]}};
}
Axes::Axes(double day) {
    static constexpr astro::EarthOrientationSample bulletinA[]{
#include "satellite_eop.inc"
    };
    const auto utc=astro::rotationDay(day);
    astro::EarthOrientation eop{astro::terrestrialDay(day),utc};
    const int row=int(std::floor(utc+ERFA_DJM00))-bulletinA[0].utcMjd;
    if(row>=0 && row+1<int(std::size(bulletinA))) {
        if(auto measured=astro::interpolateEarthOrientation(day,bulletinA[row],bulletinA[row+1])) {
            eop=*measured; bulletin=true;
        }
    }
    terrestrial=astro::celestialToTerrestrial(eop);
    double identity[3][3]{},pole[3][3]{},matrix[3][3]{};
    eraIr(identity);
    eraPom00(eop.xp,eop.yp,0.,pole);
    eraC2tcio(identity,SGP4Funcs::gstime_SGP4(ERFA_DJ00+eop.ut1Day),pole,matrix);
    for (int i=0;i<3;++i) terrestrialFromTeme[i]={matrix[i][0],matrix[i][1],matrix[i][2]};
}
solar::Vec Axes::fixed(solar::Vec v) const {
    return {terrestrialFromTeme[0].dot(v),terrestrialFromTeme[1].dot(v),terrestrialFromTeme[2].dot(v)};
}
solar::Vec Axes::world(solar::Vec teme) const {
    const auto f=fixed(teme);
    const auto g=terrestrial[0]*f.x+terrestrial[1]*f.y+terrestrial[2]*f.z;
    constexpr double obliquity=84381.448*ERFA_DAS2R;
    return {g.x,g.z*std::cos(obliquity)-g.y*std::sin(obliquity),
                g.y*std::cos(obliquity)+g.z*std::sin(obliquity)};
}
Geo geographic(solar::Vec f) {
    double major{},flatten{},lon{},lat{},alt{},xyz[]{f.x,f.y,f.z};
    eraEform(ERFA_WGS84,&major,&flatten);
    eraGc2gde(major/1000.,flatten,xyz,&lon,&lat,&alt);
    return {lat/rad,lon/rad,alt};
}
bool occulted(solar::Vec eye,solar::Vec target) {
    const auto delta=target-eye;
    const double length2=delta.dot(delta);
    if (length2==0.) return false;
    const auto closest=eye+delta*std::clamp(-eye.dot(delta)/length2,0.,1.);
    const auto radius=solar::body(solar::earth).radiusKm;
    return closest.dot(closest)<radius*radius;
}
}
