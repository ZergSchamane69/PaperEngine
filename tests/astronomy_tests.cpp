#include "explorer/ephemerides.hpp"
#include "rendering/planetary_lighting.hpp"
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
    dataTests(argv[1],std::filesystem::absolute(argv[0]).parent_path());
    const auto start=std::chrono::steady_clock::now();
    double sum=0.;
    constexpr int n=100000;
    for (int i=0;i<n;++i) sum+=solar::statesAt(9500+i*.0001).velocity[solar::moon].x;
    const auto ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/n;
    std::cout<<"Whole system provider ns/frame: "<<ns<<" checksum "<<sum<<'\n';
} catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }

