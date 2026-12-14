#pragma once
#include "eclipse_science.hpp"
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace paper::sat {
enum class Group { off, iss, stations, navigation, starlink, all };
enum class Family { stations, gps, galileo, starlink };
constexpr int issId=25544;
constexpr size_t limit=128, byteLimit=512*1024;
struct Feed { Family family; const char* file; const wchar_t* query; const wchar_t* label; };
std::span<const Feed> feeds();
bool includes(Group,Family);
struct Elements {
    std::string name, designator, epochText;
    int norad{};
    Family family{};
    double epoch{}, inclination{}, node{}, eccentricity{}, perigee{}, anomaly{}, motion{}, drag{}, dot{}, ddot{};
};
struct Orbit;
struct Satellite { Elements elements; std::shared_ptr<const Orbit> orbit; };
Satellite initialize(Elements);
struct Temestate { solar::Vec km, kmPerSecond; };
std::optional<Temestate> propagate(const Satellite&,double utcDay);
struct Axes {
    astro::Rotation terrestrial, terrestrialFromTeme;
    bool bulletin{};
    explicit Axes(double day);
    solar::Vec fixed(solar::Vec teme) const;
    solar::Vec world(solar::Vec teme) const;
};
struct Geo { double latitude, longitude, heightKm; };
Geo geographic(solar::Vec fixed);
bool occulted(solar::Vec eyeFromEarth,solar::Vec targetFromEarth);
struct Catalog {
    std::vector<Satellite> entries;
    std::string warning;
    const Satellite* find(int norad) const;
};
size_t storageBudget(Group group);
std::vector<Satellite> parse(std::string_view csv, Family);
std::filesystem::path cacheRoot();
Catalog load(Group,const std::filesystem::path&);
}
