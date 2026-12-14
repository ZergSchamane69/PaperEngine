#include "explorer/astronomical_events.hpp"
#include "explorer/astronomical_time.hpp"
#include "control/store.hpp"
#include "manager/location.hpp"
#include "explorer/solar_explorer.hpp"
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace paper;
using namespace std::chrono_literals;
constexpr double degrees=180./std::numbers::pi;
constexpr astro::ObserverSite liberty{40.6892,-74.0445}, sydney{-33.8598,151.2050};
void require(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void checkCoordinates(double day) {
    // Horizons 4.98, 2020-Dec-21 18:21:06.637 UTC, geodetic sea level, AIRLESS.
    struct Reference { solar::Body body; double azimuth, altitude; };
    struct Location { astro::ObserverSite site; std::array<Reference,4> refs; };
    const Location samples[]={
        {liberty,{{{solar::jupiter,168.549842617,27.979253988},{solar::saturn,168.556301167,28.081027131},
                   {solar::moon,108.892727689,11.631389490},{solar::sun,201.515618681,22.792650650}}}},
        {sydney,{{{solar::jupiter,143.692004213,-26.488418136},{solar::saturn,143.612788154,-26.561279913},
                   {solar::moon,213.155670382,-45.590407464},{solar::sun,122.185817098,-4.455432872}}}}
    };
    require(astro::localSkyUsesJpl(day),"expected local JPL data");
    for (const auto& [site,refs] : samples) {
        const auto sky=astro::localSky(site,day);
        for (const auto& [id,az,alt] : refs) {
            const auto value=sky[id];
            const auto deltaAz=std::remainder(value.azimuth*degrees-az,360.);
            const auto deltaAlt=value.altitude*degrees-alt;
            std::cout<<std::fixed<<std::setprecision(6)<<site.latitude<<' '<<solar::body(id).label
                     <<" Az "<<value.azimuth*degrees<<" Alt "<<value.altitude*degrees
                     <<" errors "<<deltaAz<<" / "<<deltaAlt<<" deg\n";
            require(std::abs(deltaAz)<.01 && std::abs(deltaAlt)<.01,"outside topocentric reference tolerance");
            require((value.altitude>0.)==(alt>0.),"wrong side of horizon");
        }
    }
}
void checkGalacticCulmination() {
    const auto direction=galactic::equatorial(galactic::centerRa,galactic::centerDec);
    for (const auto site : {astro::ObserverSite{52.38,0.},astro::ObserverSite{65.,0.}}) {
        astro::Horizontal best{0.,-2.};
        for (int minute=0;minute<1440;++minute) {
            const auto view=astro::horizonAxes(site,double(minute)/1440.).horizontal(direction);
            if (view.altitude>best.altitude) best=view;
        }
        std::cout<<site.latitude<<" deg N: Galactic centre culminates at "
                 <<best.altitude*degrees<<" deg, azimuth "<<best.azimuth*degrees<<" deg\n";
        const double expected=90.-site.latitude+galactic::centerDec;
        require(std::abs(best.altitude*degrees-expected)<.025 &&
                std::abs(best.azimuth*degrees-180.)<.6,"Galactic centre culmination at geometric horizon");
    }
    const auto& axes=galactic::milkyWayAxes();
    const auto lane=galactic::GalaxyField::milkyWaySky(direction);
    const auto pole=galactic::GalaxyField::milkyWaySky(axes.north);
    require(lane.level>pole.level+32,"Milky Way band should contrast with its pole");
}
void checkScene(double day) {
    GeneratorParams p;
    p.epochDay=day;
    p.daysPerSecond=0.;
    p.siteView=1;
    p.logDistance=std::log10(3.*solar::body(solar::earth).radiusKm);
    SolarExplorer scene(p);
    for (const auto site : {liberty,sydney}) {
        scene.observerSite(site);
        scene.sample(0s);
        const auto screen=scene.picking().bodies[solar::earth].center;
        const auto picked=scene.earthSurfaceAt(screen);
        require(picked && std::abs(picked->latitude-site.latitude)<.0001 &&
                std::abs(picked->longitude-site.longitude)<.0001 && scene.atSiteMarker(screen),
                "site marker and rendered surface do not align");
    }
    p.focusBody=solar::jupiter;
    p.siteView=2;
    scene.update(p,0s);
    scene.observerSite(liberty);
    scene.sample(1s);
    const auto visible=scene.picking().bodies[solar::jupiter];
    require(visible.visible && visible.marker,"Jupiter missing from Liberty Island sky");
    scene.observerSite(sydney);
    scene.sample(2s);
    require(!scene.picking().bodies[solar::jupiter].visible && (*scene.horizon())[solar::jupiter].altitude<0.,
            "Jupiter under Sydney horizon still drawn");
    require(scene.simulationDay()==day,"observer change altered clock");
    scene.observerSite({});
    scene.sample(2s);
    require(!scene.horizon(),"local view left active without a site");
}
void checkSourceAndStorage() {
    using namespace manager;
    require(locationAccessState(LocationAccess::Allowed)==LocationState::pending,"allowed fix must first be acquired");
    require(locationAccessState(LocationAccess::Denied)==LocationState::denied,"denied access not reported");
    require(locationAccessState(LocationAccess::Unspecified)==LocationState::unavailable,"missing permission not reported");
    const LocationFix fresh{liberty,10.,22s,LocationSource::Satellite};
    require(fresh.quality()==LocationState::current,"fresh satellite fix lost");
    require(LocationFix{sydney,6100.,30s,LocationSource::WiFi}.quality()==LocationState::coarse,"coarse fix not marked");
    require(LocationFix{liberty,30.,121s,LocationSource::Satellite}.quality()==LocationState::stale,"stale fix not marked");
    require(LocationFix{liberty,30.,10s,LocationSource::IPAddress}.quality()==LocationState::unavailable,
            "IP position accepted");
    require(!astro::validSite({91.,0.}) && !astro::validSite({0.,181.}),"invalid coordinates accepted");
    struct Store {
        std::filesystem::path dir=std::filesystem::temp_directory_path()/(L"PaperEngineSite"+control::uuid());
        ~Store() { std::error_code error; std::filesystem::remove(dir/L"observer-site.json",error); std::filesystem::remove(dir,error); }
    } root;
    require(!control::readObserverSite(root.dir),"unexpected default site");
    control::saveObserverSite(root.dir,liberty);
    require(control::readObserverSite(root.dir)==liberty,"manual site did not persist");
    control::saveObserverSite(root.dir,sydney);
    require(control::readObserverSite(root.dir)==sydney,"manual site could not be replaced");
    control::saveObserverSite(root.dir,{});
    require(!control::readObserverSite(root.dir),"manual site not deleted");
}
}

int main() try {
    winrt::init_apartment();
    const double day=paper::astro::fromCivil({2020,12,21,18,21,6.637}).value();
    checkCoordinates(day);
    checkGalacticCulmination();
    checkScene(day);
    checkSourceAndStorage();
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
