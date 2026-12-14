#include "explorer/astronomical_time.hpp"
#include "explorer/ephemerides.hpp"
#include "rendering/planetary_lighting.hpp"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace {
using namespace paper;
using namespace paper::solar;
constexpr double radians=std::numbers::pi/180.;

void require(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Shadow {
    Sunlight light;
    Vec closest;
    double distanceSquared;
};

Shadow shadowAt(const SystemFrame& frame) {
    require(frame.source==OrbitSource::horizons,"the test requires local JPL ephemerides");
    const auto light=sunlight(frame.position,earth);
    const auto toMoon=frame.position[moon]-frame.position[earth];
    const double sunward=toMoon.dot(light.direction);
    const auto closest=toMoon-light.direction*sunward;
    // Use the renderer's parallel sunlight model. Ignore alignments behind Earth.
    return {light,closest,sunward>0 ? closest.dot(closest) : std::numeric_limits<double>::infinity()};
}

double findMaximum(double start,double end) {
    const auto distanceSquared=[](double day) { return shadowAt(statesAt(day)).distanceSquared; };
    constexpr double step=60./astro::secondsPerDay;
    double bestDay=start;
    double bestDistance=distanceSquared(start);
    for (double day=start+step; day<end; day+=step) {
        const auto candidate=distanceSquared(day);
        if (candidate<bestDistance) {
            bestDay=day;
            bestDistance=candidate;
        }
    }
    require(bestDay>start+step && bestDay<end-step && bestDistance<distanceSquared(end),
            "maximum is not bracketed inside the calendar day");
    double left=bestDay-step, right=bestDay+step;
    while ((right-left)*astro::secondsPerDay>.005) {
        const double first=std::lerp(left,right,1./3.), second=std::lerp(left,right,2./3.);
        if (distanceSquared(first)<distanceSquared(second)) right=second;
        else left=first;
    }
    return std::lerp(left,right,.5);
}

double surfaceDistance(double latitude,double longitude,double otherLat,double otherLon,double radius) {
    const auto square=[](double v) { return v*v; };
    const double haversine=square(std::sin((latitude-otherLat)*.5))+
        std::cos(latitude)*std::cos(otherLat)*square(std::sin((longitude-otherLon)*.5));
    return 2*radius*std::asin(std::sqrt(std::clamp(haversine,0.,1.)));
}
}

int main() try {
    // The calendar date is the only event input to the search.
    const double start=astro::fromCivil({2024,4,8}).value(), end=astro::fromCivil({2024,4,9}).value();
    const double day=findMaximum(start,end);
    const auto frame=statesAt(day);
    const auto shadow=shadowAt(frame);
    const double radius=body(earth).radiusKm;
    require(shadow.distanceSquared<radius*radius,"the shadow axis misses the model Earth");
    const double sunwardSurface=std::sqrt(radius*radius-shadow.distanceSquared);
    const auto normal=(shadow.closest+shadow.light.direction*sunwardSurface)*(1./radius);
    const double solarFraction=visibility(shadow.light,normal);
    require(solarFraction<1e-8,"the renderer does not predict totality at the maximum");
    const auto local=orientation(earth,astro::rotationDay(day),frame.position).local(normal);
    const double latitude=std::atan2(local.y,std::hypot(local.x,local.z));
    const double longitude=std::atan2(local.z,local.x);
    const auto utc=astro::civilAt(day);

    // Eclipse Predictions by Fred Espenak, NASA's GSFC. Values enter only the comparison.
    // https://eclipse.gsfc.nasa.gov/SEbeselm/SEbeselm2001/SE2024Apr08Tbeselm.html
    // The same instant as 18:18:29.0 TT is 18:17:19.816 UTC (TT-UTC = 69.184 s).
    const auto reference=astro::fromCivil({2024,4,8,18,17,19.816}).value();
    const double timeDifference=(day-reference)*astro::secondsPerDay;
    const double distance=surfaceDistance(latitude,longitude,
        (25.+17.2/60.)*radians,-(104.+8.3/60.)*radians,radius);
    std::cout<<std::fixed<<std::setprecision(3)
             <<"PaperEngine maximum 2024-04-08 "<<utc.hour<<':'<<utc.minute<<':'<<utc.second<<" UTC\n"
             <<std::setprecision(5)<<"Latitude "<<latitude/radians<<" deg, longitude "<<longitude/radians<<" deg (east positive)\n"
             <<std::setprecision(3)<<"Difference from NASA (common time scale): "<<timeDifference<<" s, "
             <<distance<<" km on the model sphere\n"
             <<"Solar disk visible at maximum: "<<solarFraction*100<<"%\n";
    // Regression limits for this simplified model and event.
    require(std::abs(timeDifference)<=60. && distance<=100.,"eclipse maximum outside v0.8.0 acceptance envelope");
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
