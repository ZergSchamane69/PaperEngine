#include "astronomical_time.hpp"
#include "ephemerides.hpp"
#include "planetary_lighting.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace paper;
namespace {
void require(bool ok,const char* why) { if (!ok) throw std::runtime_error(why); }
void clockTests() {
    using namespace astro;
    require(!fromCivil({2024,2,30}) && !fromCivil({2026,1,1,23,59,60}),"invalid UTC accepted");
    const auto midnight=*fromCivil({2017,1,1});
    const auto leap=*fromCivil({2016,12,31,23,59,60});
    require(std::abs((midnight-leap)*86400-1)<1e-6 && civilAt(leap).second==60,"UTC leap second");
    const auto epoch=*fromCivil({2000,1,1,11,58,55.816});
    require(std::abs(epoch*86400)<.002,"UTC to TT/TDB at J2000");
    for (Civil c : {Civil{1901,2,3,4,5,6.789},Civil{1965,10,10,1,2,3.456},
                    Civil{2026,8,10,23,32,1.123},Civil{2099,12,31,23,59,59.123}}) {
        const auto back=civilAt(*fromCivil(c));
        require(back.year==c.year && back.month==c.month && back.day==c.day && back.hour==c.hour &&
                back.minute==c.minute && std::abs(back.second-c.second)<.00001,"calendar round trip");
    }
    ClockSettings settings{12.,1e6/86400.,100.,false};
    SimulationClock clock(settings,{0,200.,100.});
    require(std::abs(clock.at({0,202,0})-12.-2*settings.rate)<1e-12,"accelerated frame missed");
    const auto at=clock.at({0,202,0});
    settings.rate=0; clock.update(settings,{0,202,100.});
    require(clock.at({0,601,102})==at && !clock.running(at),"pause crept");
    settings.rate=-1e6/86400.; clock.update(settings,{0,602,100.});
    require(std::abs(clock.at({0,604,100.})-12.)<1e-12,"reverse jump");
    require(clock.at({0,1e8,100})==-dayLimit && !clock.running(-dayLimit),"calendar limit");
    settings.realTime=true; clock.update(settings,{0,605,104.});
    require(clock.at({0,608,105.})==105.,"current mode ignored UTC");
}
void dataTests(const std::filesystem::path& csv,const std::filesystem::path& folder) {
    using namespace solar;
    require(orbitSource(firstJplDay)==OrbitSource::horizons && orbitSource(lastJplDay)==OrbitSource::horizons,"pack unavailable");
    require(statesAt(firstJplDay-.001).source==OrbitSource::outsideTable &&
            statesAt(lastJplDay+.001).source==OrbitSource::outsideTable,"invalid source at boundary");
    require(inspectTable(folder/"absent-ephemeris")==OrbitSource::missingTable,"missing pack");
    auto bad=folder/"astronomy-damaged.tmp";
    std::filesystem::copy_file(folder/"horizons-v1.bin",bad,std::filesystem::copy_options::overwrite_existing);
    { std::fstream f(bad,std::ios::in|std::ios::out|std::ios::binary); f.put('X'); }
    const auto rejected=inspectTable(bad);
    std::filesystem::remove(bad);
    require(rejected==OrbitSource::invalidTable,"damaged pack accepted");
    constexpr int ids[]{10,199,299,399,301,499,599,699,799,899};
    // Regression envelopes for these fixed queries (km and km/s).
    constexpr double positionLimits[]{.001,4.,4.,.08,.4,.13,65.,2.,18.,52.};
    constexpr double velocityLimits[]{1e-8,.00018,.00007,.000005,.00002,.000004,.0012,.00004,.0002,.00055};
    double maxP[count]{}, maxV[count]{};
    int checked[count]{};
    std::ifstream input(csv); std::string line;
    std::getline(input,line);
    while (std::getline(input,line)) {
        std::replace(line.begin(),line.end(),',',' ');
        std::istringstream row(line);
        int target,center;
        double jd; Vec p,v;
        require(bool(row>>target>>center>>jd>>p.x>>p.z>>p.y>>v.x>>v.z>>v.y),"invalid fixture");
        const auto i=std::find(std::begin(ids),std::end(ids),target)-std::begin(ids);
        require(i<count && center==(i==sun ? 0 : i==moon ? 399 : 10),"target/center mismatch");
        const auto frame=statesAt(jd-2451545.);
        const auto parent=body(int(i)).parent;
        const State state=i==sun ? frame.sunFromSSB :
            State{frame.position[i]-frame.position[parent],frame.velocity[i]-frame.velocity[parent]};
        maxP[i]=std::max(maxP[i],(state.position-p).length());
        maxV[i]=std::max(maxV[i],(state.velocity-v).length());
        require(std::abs(state.position.length()-p.length())<=positionLimits[i],"distance residual");
        ++checked[i];
    }
    for (int i=0;i<count;++i) {
        std::cout<<ids[i]<<" max residual "<<maxP[i]<<" km, "<<maxV[i]<<" km/s\n";
        require(checked[i]==6 && maxP[i]<positionLimits[i] && maxV[i]<velocityLimits[i],"Horizons residual or row count");
    }
    const auto eclipse=statesAt(2460409.262835-2451545.);
    const auto light=sunlight(eclipse.position,earth);
    const auto moonOffset=eclipse.position[moon]-eclipse.position[earth];
    const auto impact=(moonOffset-light.direction*moonOffset.dot(light.direction)).length()/body(earth).radiusKm;
    std::cout<<"2024 eclipse axis distance / Earth radius: "<<impact<<'\n';
    require(light.count==1 && impact>.25 && impact<.45,"eclipse shadow axis missed Earth");
    require(sunlight(statesAt(2460409.262835-2451545.+1).position,earth).count==0,"next day still eclipsed");
}
}
int main(int argc,char** argv) try {
    require(argc==2,"pass reference CSV");
    clockTests(); dataTests(argv[1],std::filesystem::absolute(argv[0]).parent_path());
    const auto start=std::chrono::steady_clock::now();
    double sum=0.;
    constexpr int n=100000;
    for (int i=0;i<n;++i) sum+=solar::statesAt(9500+i*.0001).velocity[solar::moon].x;
    const auto ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/n;
    std::cout<<"Whole system provider ns/frame: "<<ns<<" checksum "<<sum<<'\n';
} catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }

