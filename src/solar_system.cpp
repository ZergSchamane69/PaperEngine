#include "solar_system.hpp"
#include <numbers>
namespace paper::solar {
namespace {
constexpr double au = 149597870.7, rad = std::numbers::pi/180;
constexpr BodyData bodies[count]{
    {"Sonne",sun,695700,0,0,0,0,0,0,1,0xffbb60},
    {"Merkur",sun,2439.4,.387099*au,.205636,7.005,252.25,77.46,48.33,87.969,0xaca298},
    {"Venus",sun,6051.8,.723336*au,.006777,3.395,181.98,131.60,76.68,224.701,0xe7c88d},
    {"Erde",sun,6371,1.000003*au,.016711,0,100.46,102.94,0,365.256,0x62a2de},
    {"Mond",earth,1737.4,384400,.0549,5.145,218.32,83.35,125.08,27.3217,0xc4c6c7},
    {"Mars",sun,3389.5,1.52371*au,.093394,1.850,-4.55,-23.94,49.56,686.980,0xd08055},
    {"Jupiter",sun,69911,5.202887*au,.048386,1.304,34.40,14.73,100.47,4332.59,0xe3bc9a},
    {"Saturn",sun,58232,9.536676*au,.053862,2.486,49.95,92.60,113.66,10759.2,0xe4ce9a},
    {"Uranus",sun,25362,19.189165*au,.047257,.773,313.24,170.95,74.02,30688.5,0x8bd4d4},
    {"Neptun",sun,24622,30.069923*au,.008590,1.770,-55.12,44.96,131.78,60182,0x416cc6}
};
}
const BodyData& body(int id) { return bodies[id]; }

Vec orbitPoint(int id,double anomaly) {
    const auto& b = body(id);
    const double x = b.axisKm*(std::cos(anomaly)-b.eccentricity);
    const double y = b.axisKm*std::sqrt(1-b.eccentricity*b.eccentricity)*std::sin(anomaly);
    const double w = (b.perihelion-b.node)*rad, node = b.node*rad, inc = b.inclination*rad;
    const double u = x*std::cos(w)-y*std::sin(w), v = x*std::sin(w)+y*std::cos(w);
    return {u*std::cos(node)-v*std::cos(inc)*std::sin(node), v*std::sin(inc),
            u*std::sin(node)+v*std::cos(inc)*std::cos(node)};
}
Positions keplerPositions(double days) {
    Positions result{};
    for (int i=1;i<count;++i) {
        const auto& b = body(i);
        const double mean = std::remainder((b.longitude-b.perihelion)*rad+
            std::remainder(days,b.periodDays)*(2*std::numbers::pi/b.periodDays),2*std::numbers::pi);
        double e = mean;
        for (int step=0;step<6;++step)
            e -= (e-b.eccentricity*std::sin(e)-mean)/(1-b.eccentricity*std::cos(e));
        result[i] = result[b.parent]+orbitPoint(i,e);
    }
    return result;
}
double closeZoom(int id) { return std::log10(body(id).radiusKm*(id==saturn ? 7. : 4.35)); }
}
