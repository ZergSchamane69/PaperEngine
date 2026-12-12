#pragma once
#include <optional>

namespace paper::astro {
inline constexpr double secondsPerDay=86400., dayLimit=36525.;
struct Civil {
    int year{}, month{}, day{}, hour{}, minute{};
    double second{};
};
// Calendar fields use UTC from 1960; earlier dates use proleptic Gregorian TT.
std::optional<double> fromCivil(Civil civil);
Civil civilAt(double tdbDay);
double terrestrialDay(double tdbDay);
double rotationDay(double tdbDay);
double nowDay();
double steadySeconds();
enum class TimeMode { media, current, anchored };
struct ClockSettings {
    double epoch{}, rate{}, reference{};
    bool realTime{};
    bool operator==(const ClockSettings&) const = default;
};
struct Reading { double media{}, steady{}, utcTdb{}; };
class SimulationClock {
    ClockSettings settings_{};
    TimeMode mode_{};
    double baseDay_{}, baseSeconds_{};
public:
    explicit SimulationClock(ClockSettings settings,Reading r);
    void update(ClockSettings settings,Reading r);
    double at(Reading r) const;
    bool running(double day) const;
};
}

