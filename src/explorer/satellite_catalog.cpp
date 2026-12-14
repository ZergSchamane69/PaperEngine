#include "satellites.hpp"
#include "astronomical_time.hpp"
#include "runtime/user_paths.hpp"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <map>
#include <stdexcept>

namespace paper::sat {
namespace {
constexpr Feed sources[]{
    {Family::stations,"stations.csv",L"GROUP=stations",L"Raumstationen"},
    {Family::gps,"gps.csv",L"GROUP=gps-ops",L"GPS"},
    {Family::galileo,"galileo.csv",L"GROUP=galileo",L"Galileo"},
    {Family::starlink,"starlink.csv",L"INTDES=2024-036",L"Starlink · Start 2024-036"}
};
std::vector<std::string> columns(std::string_view line) {
    std::vector<std::string> fields;
    size_t i=0;
    do {
        std::string value;
        if(i<line.size() && line[i]=='"') {
            ++i;
            for(;;) {
                if(i==line.size()) throw std::invalid_argument("Unclosed CSV field");
                const char ch=line[i++];
                if(ch!='"') { value+=ch; continue; }
                if(i==line.size() || line[i]!='"') break;
                value+='"'; ++i;
            }
        } else {
            const auto next=line.find(',',i);
            value=line.substr(i,next==line.npos ? line.size()-i : next-i);
            i+=value.size();
        }
        fields.push_back(std::move(value));
        if(i==line.size()) break;
        if(line[i++]!=',') throw std::invalid_argument("Invalid GP CSV separator");
    } while(i<=line.size());
    return fields;
}
template<class T> T number(std::string_view s) {
    T value{};
    if(s.starts_with('+')) s.remove_prefix(1);
    const auto r=std::from_chars(s.data(),s.data()+s.size(),value);
    if(r.ec!=std::errc{} || r.ptr!=s.data()+s.size() || !std::isfinite(double(value)))
        throw std::invalid_argument("Invalid GP number");
    return value;
}
double epoch(std::string_view s) {
    if(s.ends_with('Z')) s.remove_suffix(1);
    if(s.size()<19 || s.size()>29 || s[4]!='-' || s[7]!='-' || s[10]!='T' || s[13]!=':' || s[16]!=':')
        throw std::invalid_argument("Invalid GP UTC epoch");
    const auto two=[&](size_t i){return number<int>(s.substr(i,2));};
    auto t=astro::fromCivil({number<int>(s.substr(0,4)),two(5),two(8),two(11),two(14),number<double>(s.substr(17))});
    if(!t) throw std::invalid_argument("Invalid GP UTC date");
    return *t;
}
}
std::span<const Feed> feeds() {return sources;}
bool includes(Group g,Family f) {
    switch(g) {
    case Group::iss: case Group::stations: return f==Family::stations;
    case Group::navigation: return f==Family::gps || f==Family::galileo;
    case Group::starlink: return f==Family::starlink;
    case Group::all: return true;
    default: return false;
    }
}
std::filesystem::path cacheRoot() {return control::storeRoot()/L"Cache"/L"satellites";}
std::vector<Satellite> parse(std::string_view data,Family family) {
    if(data.empty() || data.size()>byteLimit) throw std::invalid_argument("GP file size invalid");
    std::map<std::string,size_t,std::less<>> header;
    std::vector<Satellite> out;
    while(!data.empty()) {
        const auto end=data.find('\n');
        auto line=data.substr(0,end);
        data=end==data.npos ? std::string_view{} : data.substr(end+1);
        if(line.ends_with('\r')) line.remove_suffix(1);
        if(line.empty()) continue;
        if(line.size()>4096) throw std::invalid_argument("GP record too long");
        const auto fields=columns(line);
        if(header.empty()) {
            for(size_t i=0;i<fields.size();++i)
                if(!header.emplace(fields[i],i).second) throw std::invalid_argument("Duplicate GP column");
            continue;
        }
        if(fields.size()!=header.size()) throw std::invalid_argument("Incomplete GP record");
        const auto get=[&](const char* key)->const std::string&{return fields.at(header.at(key));};
        const auto value=[&](const char* key){return number<double>(get(key));};
        for(auto [key,expected] : {std::pair{"CENTER_NAME","EARTH"},{"REF_FRAME","TEME"},
                                  {"TIME_SYSTEM","UTC"},{"MEAN_ELEMENT_THEORY","SGP4"}})
            if(header.contains(key) && get(key)!=expected) throw std::invalid_argument("Unsupported OMM convention");
        if(number<int>(get("EPHEMERIS_TYPE"))!=0) continue;
        Elements e;
        e.name=get("OBJECT_NAME"); e.designator=get("OBJECT_ID"); e.norad=number<int>(get("NORAD_CAT_ID"));
        if(family==Family::starlink && !e.name.starts_with("STARLINK-")) continue;
        e.epochText=get("EPOCH"); e.epoch=epoch(e.epochText); e.family=family;
        e.motion=value("MEAN_MOTION"); e.eccentricity=value("ECCENTRICITY");
        e.inclination=value("INCLINATION"); e.node=value("RA_OF_ASC_NODE");
        e.perigee=value("ARG_OF_PERICENTER"); e.anomaly=value("MEAN_ANOMALY");
        e.drag=value("BSTAR"); e.dot=value("MEAN_MOTION_DOT"); e.ddot=value("MEAN_MOTION_DDOT");
        out.push_back(initialize(std::move(e)));
    }
    if(out.empty()) throw std::invalid_argument("No usable SGP4 records");
    std::ranges::sort(out,{},[](const Satellite& s){return s.elements.norad==issId ? 0 : s.elements.norad;});
    if(std::adjacent_find(out.begin(),out.end(),[](auto& a,auto& b){return a.elements.norad==b.elements.norad;})!=out.end())
        throw std::invalid_argument("Duplicate NORAD ID");
    if(out.size()>40) out.resize(40);
    return out;
}
Catalog load(Group group,const std::filesystem::path& root) {
    Catalog catalog;
    for(const auto& feed : sources) {
        if(!includes(group,feed.family)) continue;
        try {
            std::ifstream in(root/feed.file,std::ios::binary|std::ios::ate);
            if(!in) continue;
            const auto length=in.tellg();
            if(length<0 || size_t(length)>byteLimit) throw std::runtime_error("Invalid cache size");
            std::string data(size_t(length),'\0');
            in.seekg(0);
            if(!in.read(data.data(),length)) throw std::runtime_error("Cache read failed");
            for(auto& s:parse(data,feed.family)) {
                if(group==Group::iss && s.elements.norad!=issId) continue;
                if(catalog.entries.size()<limit && !catalog.find(s.elements.norad))
                    catalog.entries.push_back(std::move(s));
            }
        } catch(const std::exception&){catalog.warning+=std::string(feed.file)+" ";}
    }
    return catalog;
}
const Satellite* Catalog::find(int norad) const {
    const auto it=std::ranges::find(entries,norad,[](const Satellite& s){return s.elements.norad;});
    return it==entries.end() ? nullptr : &*it;
}
}
