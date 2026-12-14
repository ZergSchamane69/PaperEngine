#include "ephemerides.hpp"
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstring>
#include <span>
#include <string>

namespace paper::solar {
namespace {
constexpr int targets[]{10,199,299,399,301,499,599,699,799,899};
constexpr unsigned char digest[]{0x2c,0x09,0x0b,0x8d,0x2e,0xf7,0x58,0xd0,0x25,0x5d,0x4c,0x3b,0x51,0x29,0x74,0x7a,
                                  0xe4,0x29,0x6a,0x38,0x5d,0xf3,0x18,0x90,0x04,0xb5,0xe0,0x8e,0xa4,0x23,0x9a,0xa1};
struct Mapping {
    HANDLE file=INVALID_HANDLE_VALUE, mapping{};
    unsigned char* bytes{};
    ~Mapping() {
        if (bytes) UnmapViewOfFile(bytes);
        if (mapping) CloseHandle(mapping);
        if (file!=INVALID_HANDLE_VALUE) CloseHandle(file);
    }
};
struct Track { const unsigned char* samples{}; double step{}; unsigned size{}; };
template<class T> T take(const unsigned char*& bytes) {
    T value;
    std::memcpy(&value,bytes,sizeof(value));
    bytes+=sizeof(value);
    return value;
}
struct Table {
    Mapping map;
    OrbitSource status=OrbitSource::invalidTable;
    std::array<Track,count> tracks{};
    explicit Table(const std::filesystem::path& path) {
        map.file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (map.file==INVALID_HANDLE_VALUE) {
            if (GetLastError()==ERROR_FILE_NOT_FOUND || GetLastError()==ERROR_PATH_NOT_FOUND) status=OrbitSource::missingTable;
            return;
        }
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(map.file,&size) || size.QuadPart!=9349920) return;
        map.mapping=CreateFileMappingW(map.file,nullptr,PAGE_READONLY,0,0,nullptr);
        if (!map.mapping) return;
        map.bytes=static_cast<unsigned char*>(MapViewOfFile(map.mapping,FILE_MAP_READ,0,0,0));
        if (!map.bytes) return;
        unsigned char actual[32]{};
        if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,map.bytes,size.LowPart,actual,sizeof(actual))<0 ||
            std::memcmp(actual,digest,sizeof(actual)) || std::memcmp(map.bytes,"PEJPL001",8)) return;
        const unsigned char* p=map.bytes+8;
        const auto end=map.bytes+size.LowPart;
        static_assert(sizeof(State)==48);
        for (int i=0;i<count;++i) {
            if (end-p<28) return;
            const auto target=take<int32_t>(p), origin=take<int32_t>(p);
            const auto first=take<double>(p), step=take<double>(p);
            const auto n=take<uint32_t>(p);
            if (target!=targets[i] || origin!=(i==sun ? 0 : i==moon ? 399 : 10) ||
                first!=firstJplDay || !(step>0) || n<2 || n>size_t(end-p)/sizeof(State) ||
                first+step*(n-1)<lastJplDay) return;
            tracks[i]={p,step,n};
            p+=n*sizeof(State);
        }
        if (p==end) status=OrbitSource::horizons;
    }
};
const Table& table() {
    static const Table t([] {
        std::wstring name(32768,L'\0');
        const auto n=GetModuleFileNameW(nullptr,name.data(),DWORD(name.size()));
        if (!n || n>=name.size()) return std::filesystem::path{};
        name.resize(n);
        return std::filesystem::path(name).parent_path()/L"horizons-v1.bin";
    }());
    return t;
}
State interpolate(const Track& track,double day) {
    const double knot=(day-firstJplDay)/track.step;
    const unsigned i=std::min(unsigned(knot),track.size-2);
    const double u=knot-i, seconds=track.step*86400.;
    const unsigned char* p=track.samples+i*sizeof(State);
    const auto a=take<State>(p), b=take<State>(p);
    // Difference form preserves small displacements at outer-planet distances.
    const Vec delta=b.position-a.position;
    const Vec c=delta*3-(a.velocity*2+b.velocity)*seconds;
    const Vec d=(a.velocity+b.velocity)*seconds-delta*2;
    auto world=[](Vec v)->Vec { return {v.x,v.z,v.y}; };
    return {world(a.position+(a.velocity*seconds+(c+d*u)*u)*u),
            world(a.velocity+(c*2+d*(3*u))*(u/seconds))};
}
}
OrbitSource inspectTable(const std::filesystem::path& path) { return Table(path).status; }
OrbitSource orbitSource(double day) {
    if (!(day>=firstJplDay && day<=lastJplDay)) return OrbitSource::outsideTable;
    return table().status;
}
SystemFrame statesAt(double day) {
    SystemFrame frame;
    frame.source=orbitSource(day);
    if (frame.source!=OrbitSource::horizons) {
        frame.position=keplerPositions(day);
        const auto before=keplerPositions(day-1./86400), after=keplerPositions(day+1./86400);
        for (int i=0;i<count;++i) frame.velocity[i]=(after[i]-before[i])*.5;
        return frame;
    }
    const auto& tracks=table().tracks;
    frame.sunFromSSB=interpolate(tracks[sun],day);
    for (int i=1;i<count;++i) {
        const auto state=interpolate(tracks[i],day);
        const int parent=body(i).parent;
        frame.position[i]=frame.position[parent]+state.position;
        frame.velocity[i]=frame.velocity[parent]+state.velocity;
    }
    return frame;
}
Positions positions(double day) { return statesAt(day).position; }
}

