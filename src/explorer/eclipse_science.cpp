#include "eclipse_science.hpp"
#include "astronomical_time.hpp"
#include "ephemerides.hpp"
#include "rendering/planetary_lighting.hpp"
#include <erfa.h>
#include <erfam.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace paper::astro {
namespace {
using solar::Vec;
constexpr double lightKmPerDay=299792.458*secondsPerDay;
Vec equatorial(Vec v) {
    // Horizons ecliptic J2000 conversion. Input world axes are (X,Z,Y).
    const double obliquity=84381.448*ERFA_DAS2R;
    const double c=std::cos(obliquity), s=std::sin(obliquity);
    return {v.x,c*v.z-s*v.y,s*v.z+c*v.y};
}
solar::SystemFrame jplFrame(double tdbDay) {
    auto frame=solar::statesAt(tdbDay);
    if (frame.source!=solar::OrbitSource::horizons)
        throw std::runtime_error("eclipse analysis requires JPL ephemerides including light time");
    return frame;
}
Vec barycentric(const solar::SystemFrame& frame,int id) {
    return frame.sunFromSSB.position+frame.position[id];
}
Vec receptionVector(int id,Vec initial,Vec observer,double tdbDay) {
    // Converged Newtonian reception light time, holding the observer at reception.
    auto delta=initial-observer;
    for (int i=0;i<3;++i)
        delta=barycentric(jplFrame(tdbDay-delta.length()/lightKmPerDay),id)-observer;
    return equatorial(delta);
}
Vec aberrated(Vec vector,Vec beta,double sunDistanceAu) {
    const double distance=vector.length();
    const auto direction=vector*(1./distance);
    double natural[]{direction.x,direction.y,direction.z}, velocity[]{beta.x,beta.y,beta.z}, apparent[3]{};
    eraAb(natural,velocity,sunDistanceAu,std::sqrt(1.-beta.dot(beta)),apparent);
    return Vec{apparent[0],apparent[1],apparent[2]}*distance;
}
Vec transform(const Rotation& matrix,Vec v) {
    return {matrix[0].dot(v),matrix[1].dot(v),matrix[2].dot(v)};
}
double diskFraction(Vec toSun,Vec toMoon) {
    const double solarDistance=toSun.length();
    return solar::visibleSun(toSun*(1./solarDistance),
        std::asin(solar::body(solar::sun).radiusKm/solarDistance),toMoon,solar::body(solar::moon).radiusKm);
}
}

EclipseMaximum apparentEclipseAt(double tdbDay) {
    const auto frame=jplFrame(tdbDay);
    const auto observer=barycentric(frame,solar::earth);
    const auto beta=equatorial(frame.sunFromSSB.velocity+frame.velocity[solar::earth])*
        (secondsPerDay/lightKmPerDay);
    const auto sun=receptionVector(solar::sun,barycentric(frame,solar::sun),observer,tdbDay);
    const auto moon=receptionVector(solar::moon,barycentric(frame,solar::moon),observer,tdbDay);
    const double distanceAu=sun.length()/(ERFA_DAU/1000.);
    const auto apparentSun=aberrated(sun,beta,distanceAu);
    const auto apparentMoon=aberrated(moon,beta,distanceAu);
    const auto axis=apparentSun-apparentMoon;
    const auto direction=axis*(1./axis.length());
    const auto closest=apparentMoon-direction*apparentMoon.dot(direction);
    return {tdbDay,apparentSun,apparentMoon,direction,closest};
}
Vec apparentFromEarth(int body,double day) {
    const auto frame=jplFrame(day);
    const auto observer=barycentric(frame,solar::earth);
    const auto beta=equatorial(frame.sunFromSSB.velocity+frame.velocity[solar::earth])*
        (secondsPerDay/lightKmPerDay);
    const double sunAu=(frame.position[solar::sun]-frame.position[solar::earth]).length()/(ERFA_DAU/1000.);
    return aberrated(receptionVector(body,barycentric(frame,body),observer,day),beta,sunAu);
}
std::optional<EclipseMaximum> greatestEclipse(double start,double end,double scan,double tolerance) {
    const double duration=(end-start)*secondsPerDay;
    if (!std::isfinite(duration) || duration<=0 || !std::isfinite(scan) || scan<=0 ||
        !std::isfinite(tolerance) || tolerance<=0 || scan>=duration ||
        tolerance<1e-4 || duration/scan>1e6)
        throw std::invalid_argument("invalid eclipse search interval or resolution");
    const auto metric=[&](double seconds) {
        const auto shadow=apparentEclipseAt(start+seconds/secondsPerDay);
        if (shadow.moon.dot(shadow.axis)<=0) return std::numeric_limits<double>::infinity();
        return shadow.closest.dot(shadow.closest);
    };
    double best=0, minimum=metric(0);
    for (double seconds=scan;seconds<duration;seconds+=scan) {
        const auto candidate=metric(seconds);
        if (candidate<minimum) {
            best=seconds;
            minimum=candidate;
        }
    }
    if (best==0 || minimum>=metric(duration)) return {};
    double left=best-scan, right=std::min(duration,best+scan);
    if (metric(left)<=minimum || metric(right)<=minimum) return {};
    // At the minimum, differences between very close metric samples can be
    // smaller than interpolation roundoff. Bracket the zero of the slope using
    // a symmetric seconds-wide stencil, then bisect on the slope.
    const double halfWindow=std::min(2.,scan/8.);
    const auto slope=[&](double seconds) {
        return metric(std::min(duration,seconds+halfWindow))-metric(std::max(0.,seconds-halfWindow));
    };
    if (!(slope(left)<0. && slope(right)>0.)) return {};
    while (right-left>tolerance) {
        const double middle=std::lerp(left,right,.5);
        if (slope(middle)<0.) left=middle;
        else right=middle;
    }
    return apparentEclipseAt(start+std::lerp(left,right,.5)/secondsPerDay);
}

std::optional<EclipseSite> eclipseSite(const EclipseMaximum& eclipse,const EarthOrientation& eop) {
    const auto rotation=celestialToTerrestrial(eop);
    const auto offset=transform(rotation,eclipse.closest);
    const auto direction=transform(rotation,eclipse.axis);
    double major{},flattening{};
    eraEform(ERFA_WGS84,&major,&flattening);
    major*=.001; // ERFA ellipsoid axes are in metres.
    const double minor=major*(1.-flattening);
    const auto scale=[&](Vec v) -> Vec { return {v.x/major,v.y/major,v.z/minor}; };
    const auto p=scale(offset), v=scale(direction);
    const double linear=p.dot(v), quadratic=v.dot(v);
    const double discriminant=linear*linear-quadratic*(p.dot(p)-1.);
    if (discriminant<0) return {};
    const double along=(-linear+std::sqrt(discriminant))/quadratic; // Sunward intersection.
    const auto point=offset+direction*along;
    double xyz[]{point.x,point.y,point.z},longitude{},latitude{},height{};
    if (eraGc2gde(major,flattening,xyz,&longitude,&latitude,&height)!=0) return {};
    const auto toSun=transform(rotation,eclipse.sun)-point, toMoon=transform(rotation,eclipse.moon)-point;
    const Vec normal{std::cos(latitude)*std::cos(longitude),std::cos(latitude)*std::sin(longitude),std::sin(latitude)};
    if (normal.dot(toSun)<=0 || toMoon.dot(direction)<=0) return {};
    const double sunRadius=solar::body(solar::sun).radiusKm, moonRadius=solar::body(solar::moon).radiusKm;
    const double visible=diskFraction(toSun,toMoon);
    const double centres=(eclipse.sun-eclipse.moon).length(), behind=toMoon.dot(direction);
    const double inner=(sunRadius-moonRadius)/centres, outer=(sunRadius+moonRadius)/centres;
    return EclipseSite{{latitude,longitude},visible,(moonRadius-behind*inner)/std::sqrt(1.-inner*inner),
        (moonRadius+behind*outer)/std::sqrt(1.-outer*outer)};
}

EclipseIllumination::EclipseIllumination(const EclipseMaximum& eclipse,const EarthOrientation& orientation) {
    const auto rotation=celestialToTerrestrial(orientation);
    sun_=transform(rotation,eclipse.sun);
    moon_=transform(rotation,eclipse.moon);
}

double EclipseIllumination::visibleFraction(Vec normal) const {
    constexpr double flattening=1./298.257223563, eccentricitySquared=flattening*(2.-flattening);
    const double r=equatorialRadiusKm/std::sqrt(1.-eccentricitySquared*normal.z*normal.z);
    const Vec point{r*normal.x,r*normal.y,r*(1.-eccentricitySquared)*normal.z};
    const auto toSun=sun_-point;
    if (normal.dot(toSun)<=0.) return 1.;
    return diskFraction(toSun,moon_-point);
}
}

