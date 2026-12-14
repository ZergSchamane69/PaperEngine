#include "explorer/astronomical_time.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace paper;
namespace {
void require(bool ok,const char* why) { if (!ok) throw std::runtime_error(why); }
void clockTests() {
    using namespace astro;
    require(!fromCivil({2024,2,30}) && !fromCivil({2026,1,1,23,59,60}),"invalid UTC accepted");
    const auto midnight=fromCivil({2017,1,1}).value();
    const auto leap=fromCivil({2016,12,31,23,59,60}).value();
    require(std::abs((midnight-leap)*86400-1)<1e-6 && civilAt(leap).second==60,"UTC leap second");
    const auto epoch=fromCivil({2000,1,1,11,58,55.816}).value();
    require(std::abs(epoch*86400)<.002,"UTC to TT/TDB at J2000");
    for (Civil c : {Civil{1901,2,3,4,5,6.789},Civil{1965,10,10,1,2,3.456},
                    Civil{2026,8,10,23,32,1.123},Civil{2099,12,31,23,59,59.123}}) {
        const auto back=civilAt(fromCivil(c).value());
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
}

int main() try {
    clockTests();
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
