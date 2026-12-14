#include "planetary_material.hpp"
#include <algorithm>
#include <numbers>

namespace paper::solar {
namespace {
constexpr double pi=std::numbers::pi, turn=2*pi;
constexpr int mapWidth=256, mapHeight=128;
#include "planetary_albedo.inc"

double smooth(double a,double b,double x) {
    const auto t=std::clamp((x-a)/(b-a),0.,1.);
    return t*t*(3-2*t);
}
double band(double value,double center,double width) {
    return 1-smooth(.36,1.,std::abs(value-center)/width);
}
double stepped(double value,int steps) {
    return std::round(std::clamp(value,0.,1.)*steps)/steps;
}

double texture(const uint8_t* atlas,int width,double longitude,double latitude) {
    const double u=longitude*width-.5;
    const double v=std::clamp(latitude*(width/2)-.5,0.,width/2-1.);
    const int col=int(std::floor(u)), row=int(v), bottom=std::min(row+1,width/2-1);
    const int left=col&(width-1), right=(col+1)&(width-1);
    return std::lerp(std::lerp(double(atlas[row*width+left]),double(atlas[row*width+right]),u-col),
                     std::lerp(double(atlas[bottom*width+left]),double(atlas[bottom*width+right]),u-col),v-row)/255.;
}
double albedo(const uint8_t* atlas,Vec n,double detail,double apparentRadius) {
    if (detail<=0.) return .5;
    const double longitude=std::atan2(n.z,n.x)/turn+.5;
    const double latitude=.5-std::asin(std::clamp(n.y,-1.,1.))/pi;
    const double fine=smooth(15.,55.,apparentRadius);
    if (fine==1.) return std::lerp(.5,texture(atlas,mapWidth,longitude,latitude),detail);
    const auto coarse=texture(atlas+mapWidth*mapHeight,mapWidth/2,longitude,latitude);
    const auto value=fine>0. ? std::lerp(coarse,texture(atlas,mapWidth,longitude,latitude),fine) : coarse;
    return std::lerp(.5,value,detail);
}
struct Material {
    uint32_t soil, highlight, atmosphere;
    double floor, twilight, rim, reflectance;
};
constexpr Material materials[count]{
    {0xc55318,0xffe7a7,0xffb859,0,0,0,1},
    {0x504d4b,0xd9cfc3,0, .022,0,0,.77},
    {0xa28553,0xffecd0,0xffe4a7, .035,.075,.24,1.},
    {},
    {0x44484c,0xe2dfd8,0, .032,0,0,.79},
    {0xa64d2f,0xf4b17c,0xfbb88e, .032,.018,.15,.96},
    {0xa66a49,0xffe3bb,0xd2c6b9, .035,.038,.10,1.},
    {0x9b7852,0xffe4aa,0xffdda3, .045,.045,.12,1.},
    {0x578b92,0xb5e3dd,0x8cdee3, .047,.05,.16,.92},
    {0x2855a0,0x82b6eb,0x7ebdf1, .040,.040,.18,1.}
};
}

std::optional<RingHit> ringHit(Vec eye,Vec direction,Vec pole) {
    const double denominator=direction.dot(pole);
    if (std::abs(denominator)<1e-7) return {};
    const double distance=-eye.dot(pole)/denominator;
    if (distance<=1e-6) return {};
    const auto point=eye+direction*distance;
    return RingHit{point,distance,point.length()};
}

RingBand ringBand(double radius,double footprint) {
    footprint=std::max(1e-6,footprint);
    struct Band { double inner,outer,opacity; uint32_t color; };
    constexpr Band bands[]{
        {74658./58232.,92000./58232.,.44,0x9b8a80},   // C
        {92000./58232.,117580./58232.,.91,0xefd4a9}, // B
        {122170./58232.,ringOuter,.76,0xc8b7a2},     // A
    };
    double depth=0.;
    uint32_t color=0;
    for (const auto& b : bands) {
        const double fraction=std::max(0.,std::min(radius+footprint,b.outer)-std::max(radius-footprint,b.inner))/(2*footprint);
        const double weight=b.opacity*fraction;
        if (weight>0.) {
            depth+=weight;
            color=mixInk(color,b.color,weight/depth);
        }
    }
    const double grooves=(.66+.34*std::cos(93.*radius))*(1-smooth(.012,.05,footprint));
    const double opacity=depth*(1-.16*grooves);
    return {opacity,color};
}

double ringTransmission(Vec point,Vec pole,Vec sunlight,double angularRadius) {
    const auto hit=ringHit(point,sunlight,pole);
    if (!hit) return 1.;
    const double incidence=std::max(.08,std::abs(sunlight.dot(pole)));
    const auto pass=ringBand(hit->radius,std::clamp(hit->distance*angularRadius/incidence,.001,.09));
    return 1.-.92*pass.opacity;
}

SurfaceSample planetSurface(int id,const SurfaceNoise& noise,const AsciiRamp& ramp,Vec n,
                            double mu,double view,double detail,double apparentRadius,
                            double exposure,double sunVisibility) {
    const auto& m=materials[id];
    const auto field=[&](double x,double y,double z) {
        return detail>0. ? noise.field(x*n.x+13.7,y*n.y+18.1,z*n.z+12.8) : .5;
    };
    double value=.55, spot=0., ice=0.;
    switch (id) {
    case sun: {
        const double granulation=std::lerp(.5,field(20.,21.,20.),detail);
        const double limb=.57+.43*std::sqrt(view);
        return {ramp.level(.55+.43*limb*(.50+.50*granulation)),
                mixInk(m.soil,m.highlight,stepped(limb*(.52+.48*granulation),20))};
    }
    case mercury: value=albedo(mercuryMap,n,detail,apparentRadius); break;
    case moon: value=albedo(moonMap,n,detail,apparentRadius); break;
    case venus: {
        const double turbulence=field(5.,13.,5.);
        const double jet=.5+.5*std::sin(14*n.y+3*(turbulence-.5)+1.4*n.x*n.z);
        value=.72+detail*(.22*(turbulence-.5)+.23*(jet-.5));
        break;
    }
    case mars:
        value=albedo(marsMap,n,detail,apparentRadius);
        ice=smooth(.927,.976,std::abs(n.y)+detail*.025*(field(7.,7.,7.)-.5));
        break;
    case jupiter: {
        const double flow=field(6.,36.,6.);
        const double y=n.y+.027*detail*(2*flow-1);
        const double belts=.56*band(y,-.26,.13)+.53*band(y,.26,.12)+
                           .24*band(y,.57,.12)+.25*band(y,-.62,.16);
        value=.86-belts*(.66+.34*detail)+detail*.13*(flow-.5);
        if (detail>0. && std::abs(n.y+.375)<.18 && n.x>0) {
            const double x=std::atan2(n.z,n.x)/.23, dy=(n.y+.375)/.116;
            const double ellipse=x*x+dy*dy;
            const double rim=band(ellipse,.85,.42);
            value=std::lerp(value,.95,.55*rim*detail);
            spot=detail*(1-smooth(.44,.92,ellipse));
        }
        break;
    }
    case saturn: {
        const double flow=field(3.2,18.,3.2);
        value=.72+.15*std::cos(17*n.y+detail*.7*(flow-.5))+.12*detail*(flow-.5)-.17*n.y*n.y;
        break;
    }
    case uranus:
        value=.71+.12*n.y+.047*std::cos(12*n.y)+detail*.07*(field(4.,11.,4.)-.5);
        break;
    case neptune: {
        const double flow=field(5.,14.,5.);
        value=.52+.11*std::sin(11*n.y)+detail*.23*(flow-.5)
            +.16*detail*smooth(.58,.74,field(8.,26.,8.));
        break;
    }
    }
    value=std::clamp(value,0.,1.);
    auto albedoInk=mixInk(m.soil,m.highlight,stepped(value,16));
    if (spot>0.) albedoInk=mixInk(albedoInk,0xad422b,stepped(spot,12));
    if (ice>0.) albedoInk=mixInk(albedoInk,0xf8e9dc,stepped(ice,10));
    const double lambert=diffuse(mu,m.twilight)*sunVisibility;
    const double brightness=m.reflectance*(m.floor+.96*exposure*std::sqrt(lambert));
    const double limb=1-view;
    const double haze=m.rim*limb*limb*limb*smooth(-.12,.54,mu)*sunVisibility;
    const auto ink=mixInk(mixInk(0x06080f,albedoInk,stepped(brightness,23)),
                          m.atmosphere,stepped(haze,16));
    const auto density=.16+brightness*(.55+.36*value+.10*ice)+.23*haze;
    return {ramp.level(density),ink};
}

SurfaceSample ringSurface(const AsciiRamp& ramp,const Sunlight& light,Vec pole,Vec ray,
                          const RingHit& hit,RingBand sample,SurfaceSample behind) {
    if (sample.opacity<=0.) return behind;
    const double fromSun=visibleSun(light.direction,light.angularRadius,hit.point*(-1),1.)
        *visibility(light,hit.point);
    const double incidence=std::abs(pole.dot(light.direction));
    const double facing=std::abs(pole.dot(ray));
    const bool transmitted=pole.dot(light.direction)*pole.dot(ray)>0.;
    const double reflected=std::sqrt(incidence)*fromSun*(transmitted ? .44 : 1.);
    const double tone=std::sqrt(reflected);
    const double glow=.032+1.12*tone*light.exposure;
    const auto ink=mixInk(0x080a10,sample.color,stepped(glow,26));
    const double opacity=std::clamp(sample.opacity/std::sqrt(std::max(.39,facing)),0.,1.);
    if (behind.ink) return {
        GlyphId(std::lround(std::lerp(double(behind.level),double(ramp.level(.23+.72*tone)),opacity))),
        mixInk(behind.ink,ink,stepped(opacity,16))};
    return {ramp.level((.20+.79*tone)*opacity),ink};
}
}
