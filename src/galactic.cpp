#include "galactic.hpp"
#include <cwctype>
#include <numbers>
#include <string>

namespace paper::galactic {
namespace {
constexpr double rad=std::numbers::pi/180.;
struct Astrometry {
    double ra,dec,parallax,pmRaStar,pmDec,epoch;
    Vec position() const {
        const double years=neighborhoodEpoch-epoch;
        const double raAtEpoch=ra+years*pmRaStar/(3600000.*std::cos(dec*rad));
        const double decAtEpoch=dec+years*pmDec/3600000.;
        return equatorial(raAtEpoch,decAtEpoch)*(1000./parallax);
    }
};
// Gaia DR4 Nearest Stars Dynamics, model_type=lin, and Hipparcos new reduction I/311.
constexpr Astrometry proximaData{217.388888733288,-62.675754506904,768.0835,-3782.1462,769.6695,2017.5};
constexpr Astrometry barnardData{269.448167362649,4.743738142058,546.9887,-801.9548,10368.1561,2017.5};
constexpr Astrometry siriusData{101.28854105,-16.71314306,379.21,-546.01,-1223.07,1991.25};
// Akeson et al. (2021), Tables 8-9.
constexpr Astrometry alphaData{219.85892215,-60.83163195,750.81,-3639.95,700.40,2019.5};
constexpr std::wstring_view gaia=L"Gaia DR4 · Nearest Stars Dynamics";
constexpr std::wstring_view alma=L"Akeson et al. 2021 · ALMA";
constexpr std::wstring_view hipparcos=L"Hipparcos · I/311 · HIP 32349";

Vec alphaSeparationKm() {
    // Table 12, 2019.50: differential B−A, east/north projected in the common tangent plane.
    const Vec east=equatorial(alphaData.ra+90,0),north=equatorial(alphaData.ra,alphaData.dec+90);
    return (east*(-1.555)+north*4.952)*(1000./alphaData.parallax*auKm);
}
}

Vec equatorial(double raDegrees,double decDegrees) {
    const double ra=raDegrees*rad, dec=decDegrees*rad;
    const double y=std::cos(dec)*std::sin(ra), z=std::sin(dec);
    constexpr double tilt=23.439291111*rad;
    return {std::cos(dec)*std::cos(ra),z*std::cos(tilt)-y*std::sin(tilt),y*std::cos(tilt)+z*std::sin(tilt)};
}
const GalacticAxes& milkyWayAxes() {
    static const auto axes=[] {
        const auto z=equatorial(192.85948,27.12825);
        const auto towardSun=equatorial(centerRa,centerDec)*(-1.);
        const Vec side{z.y*towardSun.z-z.z*towardSun.y,z.z*towardSun.x-z.x*towardSun.z,
                       z.x*towardSun.y-z.y*towardSun.x};
        const auto y=side*(1./side.length());
        return GalacticAxes{{y.y*z.z-y.z*z.y,y.z*z.x-y.x*z.z,y.x*z.y-y.y*z.x},y,z};
    }();
    return axes;
}
const Object& object(int target) {
    static const Vec center=equatorial(centerRa,centerDec)*8200.;
    static const Vec m31=equatorial(10.685,41.269)*770000.;
    static const Vec proximaPc=proximaData.position(), siriusPc=siriusData.position(), alphaPc=alphaData.position();
    static const Vec alphaSeparation=alphaSeparationKm();
    static const Vec m31Site=m31+equatorial(270,4)*6900.;
    static const Object objects[count]{
        {},
        {"Solar Neighborhood","Sternumgebung",{},4,14.425,28,21,0xdfdaca},
        {"Inside the Milky Way","Innenansicht",{},0,15.2,176,5,0xd7d8ea},
        {"Milky Way","Balkenspiralgalaxie",center,15500,18.23,-108,30,0xe9cca9},
        {"Local Group","Galaxiengruppe",(center+m31)*.5,750000,19.5,52,59,0xd3c6b0},
        {"Andromeda (M31)","Spiralgalaxie",m31,23500,18.19,-23,33,0xefc99b},
        {"Triangulum (M33)","Spiralgalaxie",equatorial(23.462,30.660)*840000.,9200,17.98,44,55,0xb7d2ec},
        {"Proxima Centauri","Roter Zwerg",proximaPc,0,7.65,30,18,0xed9b75,{},107000,none,Material::stellar,L"M5.5 Ve",gaia,proximaData.epoch},
        {"Alpha Centauri AB","Doppelstern",alphaPc,0,9.52,30,18,0xffdb9e,{},0,none,Material::none,L"G2 V / K1 V",alma,alphaData.epoch},
        {"Barnards Stern","Roter Zwerg",barnardData.position(),0,7.8,30,18,0xe6a285,{},130000,none,Material::stellar,L"M4 V",gaia,barnardData.epoch},
        {"Sirius A","Weißer Hauptreihenstern",siriusPc,0,7.55,-62,10,0xc0daff,{},1190000,none,Material::stellar,L"A1 V",hipparcos,siriusData.epoch},
        {"M31 - Modellstern","Hypothetisches System",m31Site,0,6.91,30,18,0xffd5a5,{},630000,none,Material::stellar},
        {"Proxima - Modellwelt","Hypothetische Felswelt",proximaPc,0,4.21,-61,23,0xe6ac82,
            Vec{.028,.002,.025}*auKm,6600,proxima,Material::dryRock},
        {"Sirius - Modellwelt","Hypothetische Eiswelt",siriusPc,0,4.24,-116,15,0xc8e5ee,
            Vec{1.15,.06,.22}*auKm,7600,sirius,Material::ice},
        {"M31 - Modellwelt","Hypothetischer Gasriese",m31Site,0,5.23,-48,21,0xebc2a3,
            Vec{.24,-.01,.36}*auKm,65500,m31System,Material::gas},
        {"Alpha Centauri A","Gelber Hauptreihenstern",alphaPc,0,7.7,30,18,0xffdb9e,
            alphaSeparation*(-.45734),847000,none,Material::stellar,L"G2 V",alma,alphaData.epoch},
        {"Alpha Centauri B","Oranger Hauptreihenstern",alphaPc,0,7.6,30,18,0xffc089,
            alphaSeparation*.54266,598000,none,Material::stellar,L"K1 V",alma,alphaData.epoch},
        {"Orionnebel (M42)","Sternentstehungsregion",equatorial(83.82,-5.39)*414.,0,14.74,-17,21,0xe9b7c8,
            {},0,none,Material::none,{},L"Menten et al. (2007) · VLBA"},
        {"Galaktisches Zentrum","Zentralregion der Milchstraße",center,0,17.12,-61,32,0xf3c491,
            {},0,none,Material::none,{},L"Modellanker · rund 8,2 kpc"}
    };
    return objects[target];
}
int starAlias(std::wstring_view query) {
    std::wstring key;
    for (const auto ch:query) {
        const auto c=std::towlower(ch);
        if(c==L'α' || c==L'Α') key+=L"alpha";
        else if((c>=L'a' && c<=L'z') || (c>=L'0' && c<=L'9')) key+=wchar_t(c);
    }
    constexpr std::pair<std::wstring_view,int> aliases[]{
        {L"proximacentauri",proxima},{L"proxima",proxima},{L"hip70890",proxima},{L"alphacentauric",proxima},
        {L"alphacentauri",alphaCen},{L"alphacentauriab",alphaCen},{L"alphacen",alphaCen},{L"alphacenab",alphaCen},
        {L"alphacena",alphaCenA},
        {L"alphacentauria",alphaCenA},{L"hip71683",alphaCenA},{L"rigilkentaurus",alphaCenA},
        {L"alphacenb",alphaCenB},
        {L"alphacentaurib",alphaCenB},{L"hip71681",alphaCenB},{L"toliman",alphaCenB},
        {L"barnardsstern",barnard},{L"barnardsstar",barnard},{L"barnard",barnard},{L"hip87937",barnard},{L"gj699",barnard},
        {L"sirius",sirius},{L"siriusa",sirius},{L"hip32349",sirius},{L"hd48915",sirius},
        {L"m42",orion},{L"orion",orion},{L"orionnebel",orion},{L"orionnebelm42",orion},
        {L"galaktischeszentrum",galacticCenter},{L"sagittariusa",galacticCenter}
    };
    for(const auto& [alias,id]:aliases) if(key==alias) return id;
    return none;
}
double minimumZoom(int target) {
    if(target==orion) return 14.45;
    if(target==galacticCenter) return 15.6;
    if(target==alphaCen) return 8.7;
    const auto& obj=object(target);
    return obj.radiusKm>0. ? std::max(3.45,std::log10(1.65*obj.radiusKm)) : 12.;
}
int navigationId(int planet,int group,int satellite,int target) {
    if(target>none && target<count) return pickId(target);
    return planet==solar::earth && group && satellite ? solar::count+satellite : planet;
}
}
