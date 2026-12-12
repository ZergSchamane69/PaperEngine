#include "eclipse_science.hpp"
#include "astronomical_time.hpp"
#include <erfa.h>
#include <erfam.h>
#include <cmath>

namespace paper::astro {
namespace {
std::optional<double> midnightTt(int mjd) {
    Civil utc;
    double fraction{};
    if (eraJd2cal(ERFA_DJM0,double(mjd),&utc.year,&utc.month,&utc.day,&fraction)!=0) return {};
    if (const auto tdb=fromCivil(utc); tdb && utc.year>=1962) return terrestrialDay(*tdb);
    return {};
}
}
std::optional<EarthOrientation> interpolateEarthOrientation(double tdbDay,
    const EarthOrientationSample& a,const EarthOrientationSample& b) {
    if (b.utcMjd-a.utcMjd!=1) return {};
    const auto ttA=midnightTt(a.utcMjd), ttB=midnightTt(b.utcMjd);
    const double tt=terrestrialDay(tdbDay);
    if (!ttA || !ttB || !(tt>=*ttA && tt<=*ttB)) return {};
    const double weight=(tt-*ttA)/(*ttB-*ttA);
    // Interpolate UT1-TT on a uniform clock. DUT1 itself jumps at leap seconds.
    const double ut1A=(a.utcMjd-ERFA_DJM00-*ttA)+a.ut1MinusUtcSeconds/secondsPerDay;
    const double ut1B=(b.utcMjd-ERFA_DJM00-*ttB)+b.ut1MinusUtcSeconds/secondsPerDay;
    auto angle=[&](double first,double second) { return std::lerp(first,second,weight)*ERFA_DAS2R; };
    return EarthOrientation{tt,tt+std::lerp(ut1A,ut1B,weight),angle(a.xpArcsec,b.xpArcsec),
        angle(a.ypArcsec,b.ypArcsec),angle(a.dXArcsec,b.dXArcsec),angle(a.dYArcsec,b.dYArcsec)};
}
Rotation celestialToTerrestrial(const EarthOrientation& eop) {
    double x{},y{},s{},celestial[3][3]{},pole[3][3]{},matrix[3][3]{};
    eraXys06a(ERFA_DJ00,eop.ttDay,&x,&y,&s);
    x+=eop.dX;
    y+=eop.dY;
    s=eraS06(ERFA_DJ00,eop.ttDay,x,y);
    eraC2ixys(x,y,s,celestial);
    eraPom00(eop.xp,eop.yp,eraSp00(ERFA_DJ00,eop.ttDay),pole);
    eraC2tcio(celestial,eraEra00(ERFA_DJ00,eop.ut1Day),pole,matrix);
    return {{{matrix[0][0],matrix[0][1],matrix[0][2]},
             {matrix[1][0],matrix[1][1],matrix[1][2]},
             {matrix[2][0],matrix[2][1],matrix[2][2]}}};
}
}
