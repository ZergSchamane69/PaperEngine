#include "astronomical_events.hpp"
#include "astronomical_time.hpp"
#include "rendering/earth_night.hpp"
#include "ephemerides.hpp"
#include <erfa.h>
#include <erfam.h>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <vector>

namespace paper::astro {
namespace {
constexpr size_t solarEventCount=2;
constexpr double pi=std::numbers::pi;
struct Event {
    double start,end;
    EarthOrientationSample first,second;
    bool annular;
};
const auto& events() {
    static const std::array<Event,solarEventCount> values{{
        // IERS EOP 20 C04, ITRF2020, observations from the 2024 eclipse audit.
        {fromCivil({2024,4,8}).value(),fromCivil({2024,4,9}).value(),
         {60408,-.009076,.356361,-.0158648,.000311,-.000044},
         {60409,-.009206,.358843,-.0167891,.000288,-.000018},false},
        // IERS Bulletin A XXXIX 049, 2026-12-03. Both 0h UTC rows are predictions.
        {fromCivil({2027,2,6}).value(),fromCivil({2027,2,7}).value(),
         {61442,.076055,.402213,-.1527459,.000479,-.000095},
         {61443,.076315,.403388,-.1537336,.000477,-.000106},true}
    }};
    return values;
}
const Event* eventAt(double day) {
    const auto& catalog=events();
    const auto entry=std::ranges::find_if(catalog,[day](const Event& e) { return day>=e.start && day<e.end; });
    return entry==catalog.end() ? nullptr : &*entry;
}
std::optional<EclipseSite> siteAt(const Event& event,const EclipseMaximum& geometry) {
    const auto orientation=interpolateEarthOrientation(geometry.tdbDay,event.first,event.second);
    return orientation ? eclipseSite(geometry,*orientation) : std::nullopt;
}
double contact(double outside,double inside,const auto& margin) {
    for (int i=0;i<38;++i) {
        const auto middle=std::midpoint(outside,inside);
        if (margin(middle)>0.) outside=middle;
        else inside=middle;
    }
    return std::midpoint(outside,inside);
}
double minimum(double start,double end,double step,const auto& metric) {
    double best=start, value=metric(start);
    for (double day=start+step;day<end;day+=step) {
        const auto candidate=metric(day);
        if (candidate<value) { best=day; value=candidate; }
    }
    double first=std::max(start,best-step), last=std::min(end,best+step);
    while ((last-first)*secondsPerDay>.01) {
        const auto left=std::lerp(first,last,1./3.), right=std::lerp(first,last,2./3.);
        if (metric(left)<metric(right)) last=right;
        else first=left;
    }
    return std::midpoint(first,last);
}
struct LunarShadow {
    double separation, umbra, penumbra, umbraSlope, penumbraSlope;
};
double lunarDate() {
    static const double day=fromCivil({2022,11,8}).value();
    return day;
}
// Danjon's effective occulting layer, shared by contacts and surface shading.
const double lunarOcculterKm=solar::body(solar::earth).radiusKm*(1.+1./85.);
LunarShadow lunarShadow(const EclipseMaximum& geometry) {
    const auto fromSun=geometry.sun*(-1.);
    const auto fromEarth=geometry.moon;
    const double solarDistance=fromSun.length();
    const auto axis=fromSun*(1./solarDistance);
    const double along=fromEarth.dot(axis);
    const double earth=lunarOcculterKm, sun=solar::body(solar::sun).radiusKm;
    const double inner=(sun-earth)/solarDistance, outer=(sun+earth)/solarDistance;
    return {(fromEarth-axis*along).length(),earth-along*inner,earth+along*outer,inner,outer};
}
solar::Vec eclipseWorld(solar::Vec equatorial) {
    const auto world=earth::worldVector({float(equatorial.y),float(equatorial.z),float(-equatorial.x)});
    return {world.x,world.y,world.z};
}
solar::Vec unit(solar::Vec v) { return v*(1./v.length()); }
double eclipticLongitude(solar::Vec v,double day) {
    double gamma{},phi{},psi{},obliquity{},precess[3][3]{};
    eraPfw06(ERFA_DJ00,terrestrialDay(day),&gamma,&phi,&psi,&obliquity);
    eraFw2m(gamma,phi,psi,obliquity,precess);
    const auto row=[&](int i) {return solar::Vec{precess[i][0],precess[i][1],precess[i][2]}.dot(v);};
    return std::atan2(row(1)*std::cos(obliquity)+row(2)*std::sin(obliquity),row(0));
}
std::optional<PlanetEvent> makePlanetEvent(bool conjunction,Civil date,Civil nextDate) {
    const auto first=fromCivil(date).value(), last=fromCivil(nextDate).value();
    if (solar::orbitSource(first)!=solar::OrbitSource::horizons) return {};
    const int other=conjunction ? solar::jupiter : solar::sun;
    const auto peak=minimum(first,last,600./secondsPerDay,[=](double day) {
        const auto a=apparentFromEarth(solar::saturn,day), b=apparentFromEarth(other,day);
        if (conjunction) { const auto delta=unit(a)-unit(b); return delta.dot(delta); }
        const auto delta=std::remainder(eclipticLongitude(a,day)-eclipticLongitude(b,day)-pi,2*pi);
        return delta*delta;
    });
    const auto a=unit(apparentFromEarth(solar::saturn,peak)), b=unit(apparentFromEarth(other,peak));
    const auto separation=2*std::asin(std::min(1.,(a-b).length()*.5));
    const auto positions=solar::positions(peak);
    const double range=(positions[solar::saturn]-positions[conjunction ? solar::jupiter : solar::earth]).length();
    const double halfWindow=conjunction ? 2. : 3.;
    return PlanetEvent{{peak-halfWindow,peak,peak+halfWindow},separation,range};
}
double solarMargin(double day) {
    const auto eclipse=apparentEclipseAt(day);
    const auto along=eclipse.moon.dot(eclipse.axis);
    const auto moon=solar::body(solar::moon).radiusKm;
    const auto slope=(solar::body(solar::sun).radiusKm+moon)/(eclipse.sun-eclipse.moon).length();
    return (eclipse.closest.length()-moon-along*slope)/std::hypot(1.,slope)-
           EclipseIllumination::equatorialRadiusKm;
}
std::optional<EventView> makeView(const Event& event) {
    if (solar::orbitSource(event.start)!=solar::OrbitSource::horizons) return {};
    const auto maximum=greatestEclipse(event.start,event.end);
    if (!maximum) return {};
    const auto site=siteAt(event,*maximum);
    if (!site || (event.annular ? site->umbraRadiusKm>=0. : site->umbraRadiusKm<=0.)) return {};
    const auto camera=eclipseSurfaceDirection(site->location,maximum->tdbDay);
    constexpr double degrees=180./std::numbers::pi;
    return EventView{maximum->tdbDay,std::atan2(camera.x,-camera.z)*degrees,
                       std::atan2(camera.y,std::hypot(camera.x,camera.z))*degrees};
}
}

std::optional<PlanetEvent> planetEvent(EventId event) {
    if (event==EventId::saturn2025) {
        static const auto data=makePlanetEvent(false,{2025,9,21},{2025,9,22});
        return data;
    }
    if (event==EventId::jupiterSaturn2020) {
        static const auto data=makePlanetEvent(true,{2020,12,21},{2020,12,22});
        return data;
    }
    return {};
}
std::optional<PlanetSky> planetSky(PlanetObservation mode,double day) {
    if (mode==PlanetObservation::none || solar::orbitSource(day)!=solar::OrbitSource::horizons) return {};
    const auto saturn=eclipseWorld(apparentFromEarth(solar::saturn,day));
    if (mode==PlanetObservation::saturn) return PlanetSky{saturn,{},unit(saturn),.055};
    const auto jupiter=eclipseWorld(apparentFromEarth(solar::jupiter,day));
    return PlanetSky{saturn,jupiter,unit(unit(saturn)+unit(jupiter)),.25};
}

std::optional<LunarContacts> lunarContacts() {
    static const auto contacts=[]() -> std::optional<LunarContacts> {
        const double start=lunarDate(), end=fromCivil({2022,11,9}).value();
        if (solar::orbitSource(start)!=solar::OrbitSource::horizons) return {};
        const auto peak=minimum(start,end,120./secondsPerDay,[](double day) {
            return lunarShadow(apparentEclipseAt(day)).separation;
        });
        const auto margin=[](double day,int phase) {
            const auto s=lunarShadow(apparentEclipseAt(day));
            const auto moon=solar::body(solar::moon).radiusKm;
            if (phase==0) return (s.separation-s.penumbra)/std::hypot(1.,s.penumbraSlope)-moon;
            return (s.separation-s.umbra)/std::hypot(1.,s.umbraSlope)+(phase==1 ? -moon : moon);
        };
        if (margin(peak,2)>=0.) return {};
        const auto at=[&](double outside,int phase) {
            return contact(outside,peak,[&](double day) {return margin(day,phase);});
        };
        return LunarContacts{{at(start,0),peak,at(end,0)},at(start,1),at(start,2),at(end,2),at(end,1)};
    }();
    return contacts;
}
bool isLunarEventDay(double day) { return day>=lunarDate() && day<lunarDate()+1.; }
solar::Sunlight lunarEclipseLight(double day,solar::Sunlight nominal) {
    if (!isLunarEventDay(day) || solar::orbitSource(day)!=solar::OrbitSource::horizons) return nominal;
    const auto apparent=apparentEclipseAt(day);
    const auto shadow=lunarShadow(apparent);
    const double radius=solar::body(solar::moon).radiusKm;
    nominal.count=0;
    if ((shadow.separation-shadow.penumbra)/std::hypot(1.,shadow.penumbraSlope)>=radius) return nominal;
    const auto sun=eclipseWorld(apparent.sun-apparent.moon);
    nominal.direction=sun*(1./sun.length());
    nominal.angularRadius=std::asin(solar::body(solar::sun).radiusKm/sun.length());
    nominal.occluders[nominal.count++]={eclipseWorld(apparent.moon)*(-1./radius),lunarOcculterKm/radius};
    return nominal;
}

solar::Vec eclipseSurfaceDirection(GeographicPoint location,double day) {
    const auto [latitude,longitude]=location;
    const double angle=longitude+earth::greenwichRadians(rotationDay(day));
    const auto direction=earth::worldVector({float(std::cos(latitude)*std::sin(angle)),
        float(std::sin(latitude)),float(-std::cos(latitude)*std::cos(angle))});
    return {direction.x,direction.y,direction.z};
}

bool isEclipseEventDay(double day) { return eventAt(day)!=nullptr; }

std::optional<EventView> eventView(EventId event) {
    if (event==EventId::november2022) {
        const auto timing=lunarContacts();
        if (!timing) return {};
        const auto peak=timing->timeline.peak;
        const auto positions=solar::positions(peak);
        const auto eye=positions[solar::earth]-positions[solar::moon];
        constexpr double degrees=180./std::numbers::pi;
        return EventView{peak,std::atan2(eye.x,-eye.z)*degrees,std::atan2(eye.y,std::hypot(eye.x,eye.z))*degrees};
    }
    if (size_t(event)>=solarEventCount) return {};
    static const auto views=[] {
        std::array<std::optional<EventView>,solarEventCount> result;
        std::ranges::transform(events(),result.begin(),makeView);
        return result;
    }();
    return views.at(size_t(event));
}

std::optional<EventTimeline> eventTimeline(EventId event) {
    if (event==EventId::november2022) {
        const auto timing=lunarContacts();
        return timing ? std::optional(timing->timeline) : std::nullopt;
    }
    if (const auto planets=planetEvent(event)) return planets->timeline;
    if (size_t(event)>=solarEventCount) return {};
    static const auto timelines=[] {
        std::array<std::optional<EventTimeline>,solarEventCount> result;
        for (size_t i=0;i<result.size();++i) if (const auto view=eventView(EventId(i))) {
            const auto& e=events()[i];
            result[i]=EventTimeline{contact(e.start,view->day,solarMargin),view->day,
                                    contact(e.end,view->day,solarMargin)};
        }
        return result;
    }();
    return timelines.at(size_t(event));
}

std::span<const GeographicPoint> eclipseTrack(double day) {
    const auto* event=eventAt(day);
    if (!event) return {};
    static const auto paths=[] {
        std::array<std::vector<GeographicPoint>,solarEventCount> result;
        for (size_t i=0;i<result.size();++i) if (const auto t=eventTimeline(EventId(i))) {
            constexpr int steps=480;
            result[i].reserve(steps);
            for (int j=0;j<=steps;++j)
                if (const auto site=eclipseEventSite(std::lerp(t->start,t->end,double(j)/steps)))
                    result[i].push_back(site->location);
        }
        return result;
    }();
    return paths[size_t(event-events().data())];
}

std::optional<EclipseSite> eclipseEventSite(double day) {
    const auto* event=eventAt(day);
    if (!event || solar::orbitSource(day)!=solar::OrbitSource::horizons) return {};
    return siteAt(*event,apparentEclipseAt(day));
}

std::optional<EclipseIllumination> eclipseShadow(double day) {
    const auto* event=eventAt(day);
    if (!event || solar::orbitSource(day)!=solar::OrbitSource::horizons) return {};
    const auto eclipse=apparentEclipseAt(day);
    const auto moonDistance=eclipse.moon.dot(eclipse.axis);
    // Conservative global reject. All remaining surface samples use topocentric disk overlap.
    constexpr auto earthRadius=EclipseIllumination::equatorialRadiusKm;
    const auto penumbra=solar::body(solar::moon).radiusKm+(moonDistance+earthRadius)*
        (solar::body(solar::sun).radiusKm+solar::body(solar::moon).radiusKm)/
        (eclipse.sun-eclipse.moon).length();
    if (moonDistance<=0. || eclipse.closest.length()>earthRadius+penumbra) return {};
    const auto orientation=interpolateEarthOrientation(day,event->first,event->second);
    if (!orientation) return {};
    return EclipseIllumination(eclipse,*orientation);
}
}
