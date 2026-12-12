#include "solar_explorer.hpp"
#include <algorithm>
#include <cmath>

namespace paper {
namespace {
double smooth(double low,double high,double x) {
    const double t=std::clamp((x-low)/(high-low),0.,1.);
    return t*t*(3.-2.*t);
}
solar::Vec wide(universe::Vector v) { return {v.x,v.y,v.z}; }
}
void SolarExplorer::prepareNeighborhood(const View& view) {
    using namespace galactic;
    const Vec eyePc=origin_.pc+origin_.km*(1./parsecKm);
    const double solarDistance=eyePc.length();
    const double fade=smooth(10.7,12.4,std::max(view.logKm,std::log10(std::max(1.,solarDistance*parsecKm))));
    if(solarDistance>180. || !fade) {
        decltype(starRegions_){}.swap(starRegions_);
        return;
    }
    starRegions_.resize(27);
    const auto visible=[&](Point p){return p.x>=world.first.x && p.x<world.last.x && p.y>=world.first.y && p.y<world.last.y;};
    // Fixed 12 pc regions. The spherical 12 pc visibility window fits in these 27 neighbors.
    constexpr double side=12.;
    const int bx=int(std::floor(eyePc.x/side)), by=int(std::floor(eyePc.y/side)), bz=int(std::floor(eyePc.z/side));
    for(int z=bz-1;z<=bz+1;++z) for(int y=by-1;y<=by+1;++y) for(int x=bx-1;x<=bx+1;++x) {
        const Vec middle{(x+.5)*side,(y+.5)*side,(z+.5)*side};
        const auto forward=camera_.forward;
        if((middle-eyePc).dot({forward.x,forward.y,forward.z}) < -.87*side) continue;
        const auto slot=[](int n){return (n%3+3)%3;};
        auto& region=starRegions_[9*slot(z)+3*slot(y)+slot(x)];
        if(!region.ready || region.x!=x || region.y!=y || region.z!=z) {
            region.ready=true; region.x=x;region.y=y;region.z=z;
            const uint32_t seed=uint32_t(x)*73856093u ^ uint32_t(y)*19349663u ^ uint32_t(z)*83492791u;
            constexpr uint32_t colors[]{0xd5a588,0xf2d0aa,0xe3e4de,0xc0d6ed};
            for(unsigned n=0;n<region.stars.size();++n) {
                region.stars[n]={{(x+seededUnit(seed,n,1))*side,(y+seededUnit(seed,n,2))*side,(z+seededUnit(seed,n,3))*side},
                    .25+.75*seededUnit(seed,n,4),colors[std::min(3u,unsigned(4*seededUnit(seed,n,5)))]};
            }
        }
        for(const auto& star:region.stars) {
            const double range=(star.pc-eyePc).length();
            if(range>=side) continue;
            double depth{};
            if(auto screen=project(star.pc*parsecKm,depth); screen && visible(*screen)) {
                const double intensity=star.light*(1.-range/side)*fade*std::clamp((180.-solarDistance)/60.,0.,1.);
                const auto level=ramp_.level(intensity);
                if(level && fieldStars_.size()<512) fieldStars_.push_back({int(std::floor(screen->x/cellWidth)),
                    int(std::floor(screen->y/cellHeight)),ramp_[level],star.color});
            }
        }
    }
}

void SolarExplorer::prepareSystems(const View& view) {
    using namespace galactic;
    for(int id=proxima;id<count;++id) {
        if(id==alphaCen || regionTarget(id)) continue;
        const auto& obj=object(id);
        const Location location{obj.centerPc,obj.systemKm};
        const Vec toEye=origin_.relativeKm(location);
        const double range=toEye.length();
        double glow;
        if(obj.parent) {
            const double hostRadius=obj.systemKm.length();
            glow=1.-smooth(2.,6.,range/hostRadius);
            if(view.target!=id && camera_.focalLength*hostRadius/range<2*cellWidth) continue;
        } else {
            const double visibilityRange=(id==m31System ? 14000. : 17.)*parsecKm;
            glow=(1.-smooth(.55,1.,range/visibilityRange))*
                (view.anchorPc.length()>0. ? 1. : smooth(10.7,12.2,view.logKm));
        }
        if(glow<.04 || range<=obj.radiusKm) continue;
        auto& disc=systemDiscs_[id-proxima];
        const auto center=project(location,disc.depth);
        if(!center) continue;
        disc.id=solar::count+id;
        disc.center=*center;
        disc.radius=camera_.focalLength*obj.radiusKm/disc.depth;
        const double slope=std::hypot(center->x-camera_.principal.x,center->y-camera_.principal.y)/camera_.focalLength;
        const double extent=obj.radiusKm*(obj.material==Material::stellar ? 1.18 : 1.);
        disc.bound=camera_.focalLength*extent*(1+slope)/std::max(1.,disc.depth-extent)+cellHeight;
        if(center->x+disc.bound<world.first.x || center->x-disc.bound>=world.last.x ||
           center->y+disc.bound<world.first.y || center->y-disc.bound>=world.last.y) continue;
        disc.visible=true;
        disc.localEye={float(toEye.x/obj.radiusKm),float(toEye.y/obj.radiusKm),float(toEye.z/obj.radiusKm)};
        disc.detail=smooth(1.7,11.,disc.radius/cellHeight);
        disc.markerLight=glow*(obj.parent ? .53 : .74+.25*(1.-smooth(8.5,13.2,std::log10(range))));
        if(obj.parent) {
            const Vec sunward=object(obj.parent).systemKm-obj.systemKm;
            disc.light.direction=sunward*(1./sunward.length());
        }
        const double pickWidth=std::max(disc.radius,cellWidth*annotationScale_);
        const double pickHeight=std::max(disc.radius,cellHeight*annotationScale_);
        if(glow>.24) skyHits_[id]={*center,{pickWidth,0},{0,pickHeight},disc.depth,pickId(id)};
    }
    // At neighborhood scale the two components occupy one glyph. The group is only
    // a marker there, and at close range the barycenter is solely a camera target.
    auto& a=systemDiscs_[alphaCenA-proxima];
    auto& b=systemDiscs_[alphaCenB-proxima];
    if(a.visible && b.visible && a.radius<cellWidth*.7 && b.radius<cellWidth*.7 &&
        std::hypot(a.center.x-b.center.x,a.center.y-b.center.y)<cellWidth*1.6*annotationScale_) {
        auto& group=systemDiscs_[alphaCen-proxima];
        if(const auto center=project(Location{object(alphaCen).centerPc,{}},group.depth)) {
            group.center=*center;
            group.id=int(solar::count)+alphaCen;
            group.visible=true;
            group.markerLight=std::max(a.markerLight,b.markerLight);
            skyHits_[alphaCen]={*center,{cellWidth*annotationScale_,0},{0,cellHeight*annotationScale_},
                group.depth,pickId(alphaCen)};
            a.visible=b.visible=false;
            skyHits_[alphaCenA]=skyHits_[alphaCenB]={};
        }
    }
    std::ranges::sort(systemDiscs_,[](const auto& a,const auto& b){return a.depth>b.depth;});
}

const SolarExplorer::Disc* SolarExplorer::systemDisc(int id) const {
    if(id<galactic::proxima) return nullptr;
    for(const auto& disc:systemDiscs_) if(disc.visible && disc.id==solar::count+id) return &disc;
    return nullptr;
}

SurfaceSample SolarExplorer::systemSurface(const Disc& disc,const universe::Hit& hit,universe::Vector ray) const {
    using galactic::Material;
    const auto& obj=galactic::object(disc.id-solar::count);
    const auto n=wide(hit.normal);
    const double facing=std::clamp(-n.dot(wide(ray)),0.,1.);
    const double phase=double(disc.id)*.843;
    const double field=disc.detail>0. ? noise_.field(3.9*n.x+phase,5.3*n.y+17.,4.7*n.z+6.) : .5;
    if(obj.material==Material::stellar) {
        const int id=disc.id-solar::count;
        const double limb=.47+.53*std::sqrt(facing);
        const double granules=std::lerp(.5,field,disc.detail);
        const bool cool=id==galactic::sirius;
        const bool dwarf=id==galactic::proxima || id==galactic::barnard;
        const auto white=cool ? 0xf1f8ffu : dwarf ? 0xffc49bu : 0xffefdau;
        const double contrast=cool ? .78 : dwarf ? .31 : id==galactic::alphaCenB ? .43 : .65;
        const double brightness=cool ? 1.03 : dwarf ? .91 : .97;
        return {ramp_.level(brightness*(.38+.62*limb)*(.84+.16*granules)),
                mixInk(obj.color,white,contrast*limb*limb)};
    }

    uint32_t shade=obj.color;
    double texture=.52;
    switch(obj.material) {
    case Material::dryRock: {
        const double relief=smooth(.32,.68,field+.10*std::sin(n.z*5+n.x*3));
        texture=std::lerp(.55,relief,disc.detail);
        shade=mixInk(0x653924,0xdfb07b,texture);
        break;
    }
    case Material::ice: {
        const double fractures=1.-smooth(.021,.071,std::abs(field-.48));
        const double cap=smooth(.56,.94,std::abs(n.y)+.22*(field-.5));
        texture=std::lerp(.59,std::clamp(.45+.32*cap-.24*fractures+.22*field,0.,1.),disc.detail);
        shade=mixInk(0x526d92,0xd1ebee,texture);
        break;
    }
    case Material::gas: {
        const double jet=.5+.5*std::sin(19*n.y+disc.detail*(3.75*(field-.5)+.9*n.z*n.x));
        const double clouds=smooth(.35,.76,.72*jet+.28*field);
        texture=std::lerp(.63,clouds,disc.detail);
        shade=mixInk(0x88666f,0xebd2ad,texture);
        break;
    }
    default: break;
    }
    const double mu=n.dot(disc.light.direction);
    const double day=std::sqrt(solar::diffuse(mu,.085));
    const double rim=(1.-facing)*(1.-facing)*smooth(-.09,.49,mu);
    const auto ink=mixInk(mixInk(0x101524,shade,.08+.88*day),obj.color,.15*rim);
    return {ramp_.level(.19+day*(.46+.28*texture)+.16*rim),ink};
}
}
