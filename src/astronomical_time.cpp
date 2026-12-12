#include "astronomical_time.hpp"
#include <erfa.h>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace paper::astro {
namespace {
constexpr double j2000=2451545., ttMinusTai=32.184;
void initializeLeapTable() {
    // ERFA's optional mutable leap table is initialized before concurrent reads.
    static const bool ready=[] { double offset; return eraDat(2000,1,1,0,&offset)==0; }();
    (void)ready;
}
double tdbMinusTt(double days) {
    // NAIF naif0012.tls DELTET, seconds, geocentric approximation.
    const double mean=6.239996+1.99096871e-7*(days*secondsPerDay);
    return .001657*std::sin(mean+.01671*std::sin(mean));
}
bool beforeUtc(double tt) { return tt < -14610.5 + (ttMinusTai+.943482)/secondsPerDay; }
double utcDay(double tt) {
    if (beforeUtc(tt)) return tt;
    initializeLeapTable();
    double a{},b{};
    eraTaiutc(j2000,tt-ttMinusTai/secondsPerDay,&a,&b);
    return (a-j2000)+b;
}
TimeMode mode(ClockSettings s) {
    return s.realTime ? TimeMode::current : s.reference!=0 ? TimeMode::anchored : TimeMode::media;
}
}
std::optional<double> fromCivil(Civil c) {
    initializeLeapTable();
    if (!std::isfinite(c.second) || c.year<1899 || c.year>2101) return {};
    const bool utc=c.year>=1960;
    double a{}, b{};
    const int status=eraDtf2d(utc ? "UTC" : "TT",c.year,c.month,c.day,c.hour,c.minute,c.second,&a,&b);
    if (status<0 || status>=2) return {};
    double tt=(a-j2000)+b;
    if (utc) {
        double tai1{},tai2{};
        if (eraUtctai(a,b,&tai1,&tai2)<0) return {};
        tt=(tai1-j2000)+tai2+ttMinusTai/secondsPerDay;
    }
    const double day=tt+tdbMinusTt(tt)/secondsPerDay;
    if (std::abs(day)>dayLimit) return {};
    return day;
}
double terrestrialDay(double tdb) { return tdb-tdbMinusTt(tdb)/secondsPerDay; }
double rotationDay(double tdb) { return utcDay(terrestrialDay(tdb)); }
Civil civilAt(double tdb) {
    const double tt=terrestrialDay(tdb);
    Civil c;
    int clock[4]{};
    eraD2dtf(beforeUtc(tt) ? "TT" : "UTC",3,j2000,utcDay(tt),&c.year,&c.month,&c.day,clock);
    c.hour=clock[0]; c.minute=clock[1]; c.second=clock[2]+clock[3]*.001;
    return c;
}
double nowDay() {
    using namespace std::chrono;
    const auto now=system_clock::now();
    const auto midnight=floor<days>(now);
    const year_month_day date{midnight};
    const hh_mm_ss time{now-midnight};
    return fromCivil({int(date.year()),int(unsigned(date.month())),int(unsigned(date.day())),
                      int(time.hours().count()),int(time.minutes().count()),
                      double(time.seconds().count())+duration<double>(time.subseconds()).count()})
        .value_or(now<sys_days{year{2000}/1/1} ? -dayLimit : dayLimit);
}
double steadySeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
SimulationClock::SimulationClock(ClockSettings s,Reading r): settings_(s), mode_(mode(s)),baseDay_(s.epoch) {
    if (mode_==TimeMode::anchored) {
        baseDay_+=(r.utcTdb-s.reference)*secondsPerDay*s.rate;
        baseSeconds_=r.steady;
    }
}
double SimulationClock::at(Reading r) const {
    const double t=mode_==TimeMode::anchored ? r.steady : r.media;
    const double raw=mode_==TimeMode::current ? r.utcTdb : baseDay_+(t-baseSeconds_)*settings_.rate;
    return std::clamp(raw,-dayLimit,dayLimit);
}
bool SimulationClock::running(double day) const {
    return mode_==TimeMode::current || (settings_.rate>0 && day<dayLimit) || (settings_.rate<0 && day>-dayLimit);
}
void SimulationClock::update(ClockSettings s,Reading r) {
    if (s==settings_) return;
    const double previous=at(r);
    const bool newAnchor=s.reference!=settings_.reference;
    baseDay_=s.epoch!=settings_.epoch || newAnchor ? s.epoch : previous;
    mode_=mode(s);
    if (mode_==TimeMode::anchored && newAnchor) baseDay_+=(r.utcTdb-s.reference)*secondsPerDay*s.rate;
    baseSeconds_=mode_==TimeMode::anchored ? r.steady : r.media;
    settings_=s;
}
}

