#include "torus.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace paper {
namespace {
constexpr auto turn = 2*std::numbers::pi;
constexpr std::wstring_view defaultShades = L" .,:;irsXA253hMHGS#9B&@";
}
const std::array<Torus::Point,45*53>& Torus::mesh() {
    static const auto points = [] {
        std::array<Point,45*53> result{};
        size_t i = 0;
        for (int u=0; u<45; ++u) {
            const double su=std::sin(u*0.14), cu=std::cos(u*0.14);
            for (int v=0; v<53; ++v) {
                const double cv=std::cos(v*0.12), sv=std::sin(v*0.12);
                const double ring=3+cv;
                result[i++] = {ring*cu,ring*su,sv,cv*cu,cv*su,sv,cu,su};
            }
        }
        return result;
    }();
    return points;
}
Torus::Torus(CellRect area,const GeneratorParams& params)
    : area_(area), cells_(cellCount(area.width(),area.height())), depth_(cells_.size()),
      rotationX_(params.rotationX), rotationY_(params.rotationY) {
    mesh();
    setAppearance(params);
}
void Torus::setAppearance(const GeneratorParams& p) {
    major_ = p.majorRadius;
    tube_ = p.tubeRadius;
    zoom_ = p.zoom;
    brightness_ = p.brightness;
    const auto az = p.lightAzimuth*std::numbers::pi/180;
    const auto el = p.lightElevation*std::numbers::pi/180;
    const auto x = .35*std::cos(az)-.82*std::sin(az);
    const auto z = -.35*std::sin(az)-.82*std::cos(az);
    light_ = {x,-.45*std::cos(el)-z*std::sin(el),-.45*std::sin(el)+z*std::cos(el)};
    const auto ramp = p.ramp.empty() ? defaultShades : std::wstring_view(p.ramp);
    shadeCount_ = ramp.size();
    std::transform(ramp.begin(),ramp.end(),shades_.begin(),[](wchar_t ch) { return glyphId(char(ch)); });
}
void Torus::update(const GeneratorParams& p,MediaTime time) {
    if (p.rotationX!=rotationX_ || p.rotationY!=rotationY_) {
        const double seconds = std::chrono::duration<double>(time).count();
        angleX_ = std::remainder(angleX_+(seconds-anchorTime_)*rotationX_,turn);
        angleY_ = std::remainder(angleY_+(seconds-anchorTime_)*rotationY_,turn);
        anchorTime_ = seconds;
        rotationX_ = p.rotationX;
        rotationY_ = p.rotationY;
        reanchored_ = true;
    }
    setAppearance(p);
}
void Torus::project(MediaTime time) {
    std::fill(cells_.begin(),cells_.end(),GlyphId{});
    std::fill(depth_.begin(),depth_.end(),0.f);
    const auto seconds=std::chrono::duration<double>(time).count();
    const auto elapsed = seconds-anchorTime_;
    const double a=std::remainder(reanchored_ ? angleX_+elapsed*rotationX_ : seconds*rotationX_,turn);
    const double b=std::remainder(reanchored_ ? angleY_+elapsed*rotationY_ : seconds*rotationY_,turn);
    const double sa=std::sin(a), ca=std::cos(a), sb=std::sin(b), cb=std::cos(b);
    const double width=area_.width(), height=area_.height();
    const double scaleY=std::min(height*0.72,width*(double(cellWidth)/cellHeight)*0.48)*zoom_;
    const double scaleX=scaleY*cellHeight/cellWidth;
    for (auto p : mesh()) {
        if (major_!=3 || tube_!=1) {
            p.x=major_*p.cu+tube_*p.nx;
            p.y=major_*p.su+tube_*p.ny;
            p.z*=tube_;
        }
        const double ry=p.y*ca-p.z*sa, rz=p.y*sa+p.z*ca;
        const double px=p.x*cb+rz*sb, pz=-p.x*sb+rz*cb;
        if (pz+5.5 < .1) continue;
        const double invZ=1/(pz+5.5);
        const double sx=width/2+px*invZ*scaleX, sy=height/2-ry*invZ*scaleY;
        if (sx<0 || sy<0 || sx>=width || sy>=height) continue;
        const auto index=size_t(sy)*size_t(width)+size_t(sx);
        if (float(invZ)<=depth_[index]) continue;
        depth_[index]=float(invZ);
        const double ny=p.ny*ca-p.nz*sa, nz=p.ny*sa+p.nz*ca;
        const double light=(p.nx*cb+nz*sb)*light_[0]+ny*light_[1]+(-p.nx*sb+nz*cb)*light_[2];
        const auto shade=size_t(std::clamp((light*0.75+0.25)*brightness_,0.,1.)*(shadeCount_-1));
        cells_[index]=shades_[shade];
    }
}
Tile Torus::tile(const Grid& grid) const {
    return crop({area_,cells_,size_t(area_.width())},grid);
}
}
