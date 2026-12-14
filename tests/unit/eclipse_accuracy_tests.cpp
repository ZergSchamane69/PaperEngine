#include "explorer/astronomical_time.hpp"
#include "explorer/astronomical_events.hpp"
#include "explorer/eclipse_science.hpp"
#include "rendering/earth_night.hpp"
#include "rendering/planetary_lighting.hpp"
#include "explorer/solar_explorer.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {
using namespace paper::astro;
using paper::solar::Vec;
constexpr double radians=std::numbers::pi/180.;

void require(bool ok,const char* why) { if (!ok) throw std::runtime_error(why); }

std::vector<EarthOrientationSample> readEop(const std::filesystem::path& path) {
    std::ifstream input(path);
    require(bool(input),"missing IERS test fixture");
    std::vector<EarthOrientationSample> rows;
    for (std::string line;std::getline(input,line);) {
        if (line.empty() || line.front()=='#') continue;
        EarthOrientationSample row{};
        std::istringstream parser(line);
        require(bool(parser>>row.utcMjd>>row.xpArcsec>>row.ypArcsec>>row.ut1MinusUtcSeconds>>row.dXArcsec>>row.dYArcsec),
                "invalid IERS test fixture");
        rows.push_back(row);
    }
    return rows;
}

void earthTests() {
    // Match ERFA's C2t06a regression vector (MJD 53736 in TT and UT1).
    const EarthOrientation example{53736.-51544.5,53736.-51544.5,2.55060238e-7,1.860359247e-6,0,0};
    const auto matrix=celestialToTerrestrial(example);
    require(std::abs(matrix[0].x+.1810332128305897282)<1e-12 &&
            std::abs(matrix[0].y-.9834769806938592296)<1e-12 &&
            std::abs(matrix[2].z-.9999998325501747785)<1e-12,
            "ERFA reference rotation mismatch");
    for (const auto& v : matrix) require(std::abs(v.dot(v)-1.)<1e-12,"rotation changed vector length");
    require(std::abs(matrix[0].dot(matrix[2]))<1e-12,"rotation did not preserve right angles");

    // Synthetic DUT1 jump across the real 2016 leap second, with constant UT1-TAI.
    const EarthOrientationSample before{57753,0,0,-.4,0,0}, after{57754,0,0,.6,0,0};
    const auto t=fromCivil({2016,12,31,23,59,60.5}).value();
    const auto at=interpolateEarthOrientation(t,before,after);
    require(at && std::abs((at->ttDay-at->ut1Day)*secondsPerDay-68.584)<1e-5,
            "UT1 interpolation smeared the leap second");
    require(!interpolateEarthOrientation(t,before,{57755,0,0,0,0,0}),"interpolated a day with no EOP coverage");

    // Force an axis through the equator facing ITRS +Y (90 degrees east) and a miss.
    const auto axis=matrix[1];
    const auto hit=eclipseSite({0,axis*150000000.,axis*350000.,axis,{}},example);
    require(hit && std::abs(hit->location.latitude)<1e-12 &&
            std::abs(hit->location.longitude-90*radians)<1e-12 &&
            hit->visibleSolarFraction<1e-8,"equatorial axis intercept or east longitude");
    require(!eclipseSite({0,axis*150000000.,axis*350000.,axis,matrix[2]*6400.},example),
            "axis outside the polar radius reported a hit");
}

struct Reference {
    Civil utcDate;
    int ttHour, ttMinute;
    double ttSecond, latDeg, lonDeg;
};

// Straight-line distance between WGS84 ECEF surface points; at these residuals it
// differs negligibly from a surface geodesic. Angles are geodetic.
Vec wgs84Point(GeographicPoint v) {
    constexpr double major=6378.137, flattening=1./298.257223563, e2=flattening*(2.-flattening);
    const double sinLat=std::sin(v.latitude), cosLat=std::cos(v.latitude);
    const double normalRadius=major/std::sqrt(1.-e2*sinLat*sinLat);
    return {normalRadius*cosLat*std::cos(v.longitude),normalRadius*cosLat*std::sin(v.longitude),
            normalRadius*(1.-e2)*sinLat};
}
Vec normal(GeographicPoint v) {
    return {std::cos(v.latitude)*std::cos(v.longitude),std::cos(v.latitude)*std::sin(v.longitude),std::sin(v.latitude)};
}
void checkCamera(const EventView& view,GeographicPoint location) {
    const auto yaw=view.yaw*radians, pitch=view.pitch*radians;
    const auto equatorial=paper::earth::equatorial({float(std::cos(pitch)*std::sin(yaw)),
        float(std::sin(pitch)),float(-std::cos(pitch)*std::cos(yaw))});
    const auto spin=-paper::earth::greenwichRadians(rotationDay(view.day));
    const Vec facing{-equatorial.x*std::sin(spin)-equatorial.z*std::cos(spin),
        equatorial.x*std::cos(spin)-equatorial.z*std::sin(spin),equatorial.y};
    require((facing-normal(location)).length()<2e-6,"jump camera misses the rendered shadow centre");
}

void compare(const Reference& ref,const std::vector<EarthOrientationSample>& samples) {
    const int year=ref.utcDate.year,month=ref.utcDate.month,day=ref.utcDate.day;
    const auto start=fromCivil({year,month,day}).value();
    using namespace std::chrono;
    const year_month_day tomorrow{sys_days{std::chrono::year{year}/month/day}+days{1}};
    const auto end=fromCivil({int(tomorrow.year()),int(unsigned(tomorrow.month())),int(unsigned(tomorrow.day()))}).value();

    const auto began=steady_clock::now();
    const auto result=greatestEclipse(start,end);
    require(result.has_value(),"no bracketed shadow minimum");
    const auto elapsed=duration<double,std::milli>(steady_clock::now()-began).count();
    const auto finer=greatestEclipse(start,end,10.,.0005);
    require(finer.has_value(),"no shadow minimum at finer resolution");
    const double convergence=std::abs(result->tdbDay-finer->tdbDay)*secondsPerDay;

    std::optional<EarthOrientation> eop;
    for (size_t i=1;i<samples.size() && !eop;++i)
        eop=interpolateEarthOrientation(result->tdbDay,samples[i-1],samples[i]);
    require(eop.has_value(),"no observed EOP bracket for solution");
    const auto site=eclipseSite(*result,*eop);
    require(site && site->visibleSolarFraction<1e-8 && site->umbraRadiusKm>0 &&
            site->penumbraRadiusKm>site->umbraRadiusKm,"site is not in the umbra");

    // The following references are used only after the search and site calculation.
    const double ttMidnight=std::floor(terrestrialDay(start)+.5)-.5;
    const double referenceTt=ttMidnight+(ref.ttHour*3600+ref.ttMinute*60+ref.ttSecond)/secondsPerDay;
    const double dt=(terrestrialDay(result->tdbDay)-referenceTt)*secondsPerDay;
    const auto location=site->location;
    const double km=(wgs84Point(location)-wgs84Point({ref.latDeg*radians,ref.lonDeg*radians})).length();
    const auto utc=civilAt(result->tdbDay);
    std::cout<<std::fixed<<std::setprecision(3)<<year<<'-'<<month<<'-'<<day<<' '
             <<utc.hour<<':'<<utc.minute<<':'<<utc.second<<" UTC, "
             <<std::setprecision(7)<<location.latitude/radians<<", "<<location.longitude/radians
             <<std::setprecision(3)<<" deg, TT residual "<<dt<<" s, WGS84 chord "<<km<<" km, "
             <<"umbra "<<site->umbraRadiusKm<<" km, convergence "<<convergence<<" s, search "<<elapsed<<" ms\n";
    require(convergence<.03,"eclipse search failed convergence test");
    require(std::abs(dt)<2. && km<3.,"eclipse outside audit regression limits");

    if (year==2024) {
        const auto view=eventView(EventId::april2024);
        require(view && std::abs(view->day-result->tdbDay)*secondsPerDay<.005,"event jump diverged from the search");
        const auto bodyNormal=normal(location);
        const auto shadow=eclipseShadow(view->day);
        const auto later=eclipseShadow(view->day+(.5/24.));
        require(shadow && shadow->visibleFraction(bodyNormal)<1e-8,"render shadow misses maximum");
        require(later && later->visibleFraction(bodyNormal)>.15,"render shadow did not leave the maximum site");
        require(shadow->visibleFraction(bodyNormal*(-1.))==1.,"render shadow reached the far side");
        require(!eclipseShadow(fromCivil({2024,4,8,14}).value()) &&
                !eclipseShadow(fromCivil({2024,4,8,22}).value()) &&
                !eclipseShadow(end),"render shadow escaped the eclipse window");
        checkCamera(*view,location);
        std::cout<<"Event jump, rendered totality, shadow motion, far side and out-of-window checks passed.\n";
    }
}

void compareAnnular() {
    const auto start=fromCivil({2027,2,6}).value(), end=fromCivil({2027,2,7}).value();
    const auto view=eventView(EventId::february2027);
    require(view.has_value(),"annular event is unavailable");
    const auto finer=greatestEclipse(start,end,10.,.0005);
    require(finer && std::abs(view->day-finer->tdbDay)*secondsPerDay<.03,
            "annular maximum did not converge");

    // NASA's path table is in model UT. Its 71.6 s delta-T maps those times to TT.
    // IERS Bulletin C 72 keeps TAI-UTC at 37 s in February 2027, so TT-UTC is 69.184 s.
    constexpr double nasaTtMinusUt=71.6, ttMinusUtc=69.184;
    constexpr double civilOffset=nasaTtMinusUt-ttMinusUtc;
    const auto referenceDay=[](int hour,int minute,double second) {
        return fromCivil({2027,2,6,hour,minute,second+civilOffset}).value();
    };
    const auto degrees=[](double latitude,double longitude) {
        return GeographicPoint{latitude*radians,longitude*radians};
    };
    const auto report=[&](const char* label,double day,GeographicPoint reference,double nasaRatio) {
        const auto site=eclipseEventSite(day);
        const auto shadow=eclipseShadow(day);
        require(site && shadow && site->umbraRadiusKm<0. && site->penumbraRadiusKm>0.,
                "central path is not inside the antumbra");
        const auto visible=shadow->visibleFraction(normal(site->location));
        require(visible>0. && visible<1. && std::abs(visible-site->visibleSolarFraction)<1e-8,
                "annular renderer must leave a ring at the axis");
        const auto ratio=std::sqrt(1.-visible); // The lunar disk is wholly inside the solar disk here.
        require(std::abs(ratio-nasaRatio)<.003,"annular diameter ratio differs from NASA");
        const auto location=wgs84Point(site->location);
        const auto error=wgs84Point(reference)-location;
        const auto prior=eclipseEventSite(day-1./secondsPerDay);
        const auto next=eclipseEventSite(day+1./secondsPerDay);
        require(prior && next,"path tangent missing at reference instant");
        const auto velocity=(wgs84Point(next->location)-wgs84Point(prior->location))*.5;
        const auto alongSeconds=error.dot(velocity)/velocity.dot(velocity);
        const auto utc=civilAt(day);
        std::cout<<std::fixed<<std::setprecision(3)<<label<<" at "
                 <<utc.hour<<':'<<utc.minute<<':'<<utc.second<<" UTC, "<<std::setprecision(7)
                 <<site->location.latitude/radians<<", "<<site->location.longitude/radians
                 <<" deg, "<<std::setprecision(3)<<error.length()<<" km, along "<<alongSeconds
                 <<" s, visible "<<visible*100.<<"%, ratio "<<ratio<<", inner radius "
                 <<site->umbraRadiusKm<<" km\n";
        require(error.length()<5.,"annular centre off the NASA path");
    };
    // Eclipse Predictions by Fred Espenak, NASA's GSFC. Only comparison data below.
    // https://eclipse.gsfc.nasa.gov/SEpath/SEpath2001/SE2027Feb06Apath.html
    const auto nasaMaximum=referenceDay(15,59,35.7);
    const auto timeDifference=(terrestrialDay(view->day)-terrestrialDay(nasaMaximum))*secondsPerDay;
    std::cout<<std::fixed<<std::setprecision(3)<<"2027 maximum TT residual "<<timeDifference<<" s\n";
    require(std::abs(timeDifference)<3.,"annular maximum time outside tolerance");
    report("2027 maximum",view->day,degrees(-(31.+18.2/60.),-(48.+28.1/60.)),.9281);
    checkCamera(*view,eclipseEventSite(view->day).value().location);

    const auto first=degrees(-(29.+52.7/60.),-(46.+51.1/60.));
    const auto second=degrees(-(29.+25.6/60.),-(46.+21.6/60.));
    report("NASA 16:06 UT",referenceDay(16,6,0),first,.928);
    report("NASA 16:08 UT",referenceDay(16,8,0),second,.928);
    report("NASA 16:10 UT",referenceDay(16,10,0),degrees(-(28.+58.3/60.),-(45.+52.3/60.)),.928);
    constexpr double weight=(70.-civilOffset)/120.;
    report("Screenshot 16:07:10 UTC",fromCivil({2027,2,6,16,7,10}).value(),
           {std::lerp(first.latitude,second.latitude,weight),std::lerp(first.longitude,second.longitude,weight)},.928);
    require(!eclipseShadow(fromCivil({2027,2,6,12}).value()) &&
            !eclipseShadow(fromCivil({2027,2,6,20}).value()) && !eclipseShadow(end),
            "annular shadow escaped the eclipse window");
}
void checkSolarTimeline(EventId event,Civil firstTt,Civil lastTt) {
    const auto timeline=eventTimeline(event);
    require(timeline && timeline->start<timeline->peak && timeline->peak<timeline->end,"invalid solar timeline");
    const auto reference=[](Civil tt) {
        return terrestrialDay(fromCivil(tt).value())-69.184/secondsPerDay;
    };
    const double first=(terrestrialDay(timeline->start)-reference(firstTt))*secondsPerDay;
    const double last=(terrestrialDay(timeline->end)-reference(lastTt))*secondsPerDay;
    const auto begin=civilAt(timeline->start), end=civilAt(timeline->end);
    std::cout<<"Solar global P1/P4 "<<begin.hour<<':'<<begin.minute<<':'<<begin.second<<" / "
             <<end.hour<<':'<<end.minute<<':'<<end.second<<" UTC; TT residuals "<<first<<" / "<<last<<" s\n";
    require(std::abs(first)<45. && std::abs(last)<45.,"solar global contacts outside spherical model tolerance");
    const auto path=eclipseTrack(timeline->peak);
    require(path.size()>100 && (normal(path.front())-normal(path.back())).length()>.5,"missing central path");
    require(path.data()==eclipseTrack(timeline->peak).data(),"central path not reused");
}
void checkLunarTimeline() {
    const auto c=lunarContacts();
    require(c.has_value(),"lunar event unavailable");
    const std::array times{c->timeline.start,c->umbraStart,c->totalStart,c->timeline.peak,
                           c->totalEnd,c->umbraEnd,c->timeline.end};
    require(std::ranges::is_sorted(times) && c->totalEnd>c->totalStart,"contacts not in phase order");
    // Espenak EclipseWise, Herald/Sinnott DE430, TT (TD) contact times.
    // https://www.eclipsewise.com/lunar/LEprime/2001-2100/LE2022Nov08Tprime.html
    constexpr std::array<Civil,7> refs{{{2022,11,8,8,3,2.3},{2022,11,8,9,9,59.3},
        {2022,11,8,10,17,22.8},{2022,11,8,11,0,22.0},{2022,11,8,11,43,2.3},
        {2022,11,8,12,50,34.2},{2022,11,8,13,57,42.9}}};
    constexpr std::array names{"P1","U1","U2","Maximum","U3","U4","P4"};
    for (size_t i=0;i<times.size();++i) {
        const auto tt=terrestrialDay(fromCivil(refs[i]).value())-69.184/secondsPerDay;
        const auto error=(terrestrialDay(times[i])-tt)*secondsPerDay;
        const auto utc=civilAt(times[i]);
        std::cout<<"Lunar "<<names[i]<<" "<<utc.hour<<':'<<utc.minute<<':'<<utc.second<<" UTC; TT residual "<<error<<" s\n";
        require(std::abs(error)<(i==3 ? 30. : 120.),"lunar contact outside geometric model tolerance");
    }
    const auto phaseLight=[](double day) {
        using namespace paper::solar;
        const auto p=positions(day);
        const auto centre=p[earth]-p[moon];
        return visibility(lunarEclipseLight(day,sunlight(p,moon)),centre*(1./centre.length()));
    };
    require(phaseLight(c->timeline.peak)<1e-8,"rendered Moon did not enter totality");
    require(phaseLight(c->timeline.start-.02)==1. && phaseLight(c->timeline.end+.02)==1.,
            "rendered lunar shadow outside the event");
}
void checkPlanetEvents() {
    using namespace paper;
    const auto saturn=planetEvent(EventId::saturn2025), pair=planetEvent(EventId::jupiterSaturn2020);
    require(saturn && pair,"missing planetary event");
    // Independent JPL Horizons OBSERVER output, CENTER=500@399, geocentric airless 31/45.
    // Saturn opposition is interpolated from the ecliptic longitude difference.
    // For Jupiter–Saturn the squared chord minimum is a quadratic fit of one-minute samples.
    const auto oppositionRef=fromCivil({2025,9,21,5,45,38.737}).value();
    const auto conjunctionRef=fromCivil({2020,12,21,18,21,6.599}).value();
    const double oppositionError=(saturn->timeline.peak-oppositionRef)*secondsPerDay;
    const double conjunctionError=(pair->timeline.peak-conjunctionRef)*secondsPerDay;
    const double angle=pair->separationRadians/radians*60.;
    const double angleError=(angle-6.10610946)*60.;
    const auto satUtc=civilAt(saturn->timeline.peak), pairUtc=civilAt(pair->timeline.peak);
    std::cout<<"Saturn opposition "<<satUtc.hour<<':'<<satUtc.minute<<':'<<satUtc.second
             <<" UTC; Horizons residual "<<oppositionError<<" s; elongation "<<saturn->separationRadians/radians<<" deg\n"
             <<"Jupiter/Saturn minimum "<<pairUtc.hour<<':'<<pairUtc.minute<<':'<<pairUtc.second
             <<" UTC; Horizons residual "<<conjunctionError<<" s, "<<std::setprecision(6)<<angle
             <<" arcmin, angular residual "<<angleError<<" arcsec, distance "<<pair->distanceKm<<" km\n";
    require(std::abs(oppositionError)<30. && std::abs(conjunctionError)<60. && std::abs(angleError)<.1,
            "planet event outside Horizons tolerance");
    require(pair->distanceKm>600e6 && pair->timeline.start<pair->timeline.peak && pair->timeline.end>pair->timeline.peak,
            "invalid conjunction window or spatial separation");
    GeneratorParams p;
    p.ramp=L" .:-=+*#@";
    p.epochDay=pair->timeline.peak;
    p.daysPerSecond=0.;
    p.planetObservation=int(PlanetObservation::conjunction);
    SolarExplorer scene(p);
    scene.sample(paper::MediaTime{});
    const auto earth=scene.picking();
    require(!earth.bodies[solar::earth].visible && earth.bodies[solar::jupiter].visible && earth.bodies[solar::saturn].visible,
            "pair did not project into the geocentric view");
    const auto& jupiter=earth.bodies[solar::jupiter];
    const auto intersect=[&](double x,double y) {
        const auto ray=universe::ray(earth.camera,{jupiter.center.x+x*jupiter.radius,jupiter.center.y+y*jupiter.radius});
        return universe::sphereHit(jupiter.localEye,ray,{},1);
    };
    const auto center=intersect(0.,0.);
    require(center && intersect(.9,0.) && !intersect(.9,.9) && !intersect(1.05,0.),
            "distant Jupiter must have a circular silhouette");
    p.planetObservation=0;
    p.focusBody=solar::sun;
    p.logDistance=solar::systemZoom;
    scene.update(p,paper::MediaTime{});
    scene.settle();
    scene.sample(paper::MediaTime{});
    require(scene.simulationDay()==pair->timeline.peak && scene.picking().bodies[solar::sun].visible,
            "switch to system view changed time or retained observer");
}
}

int main(int argc,char** argv) try {
    require(argc==2,"pass the IERS EOP fixture");
    earthTests();
    const auto samples=readEop(argv[1]);
    // Eclipse Predictions by Fred Espenak, NASA's GSFC. All event times here are TT.
    compare({{2017,8,21},18,26,40.3,36.+58./60.,-(87.+40.3/60.)},samples);
    compare({{2024,4,8},18,18,29.,25.+17.2/60.,-(104.+8.3/60.)},samples);
    compare({{2026,8,12},17,47,5.2,65.+13.5/60.,-(25.+13.7/60.)},samples);
    compareAnnular();
    // NASA 2024 diagram (UT + model ΔT of 74.0 s) and Espenak EclipseWise 2027 TD.
    checkSolarTimeline(EventId::april2024,{2024,4,8,15,43,23.4},{2024,4,8,20,53,30.3});
    checkSolarTimeline(EventId::february2027,{2027,2,6,12,58,47.},{2027,2,6,19,2,50.3});
    checkLunarTimeline();
    checkPlanetEvents();
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}

