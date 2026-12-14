#include "solar_explorer.hpp"
#include "rendering/earth_night.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

namespace paper {
namespace {
constexpr double turn = 2*std::numbers::pi, rad = turn/360;
constexpr int skyCount = 1200;
using solar::Vec;
Vec wide(universe::Vector v) { return {v.x,v.y,v.z}; }
universe::Vector narrow(Vec v) { return {float(v.x),float(v.y),float(v.z)}; }
double seconds(MediaTime time) { return std::chrono::duration<double>(time).count(); }
astro::ClockSettings settings(const GeneratorParams& p) {
    return {p.epochDay,p.daysPerSecond,p.clockReference,p.realTime};
}
astro::Reading reading(double t,bool civil) {
    return {t,astro::steadySeconds(),civil ? astro::nowDay() : 0.};
}
double ease(double x) { x=std::clamp(x,0.,1.); return x*x*(3-2*x); }
double stellarMarker(double radius) { return 1.-ease((radius/cellHeight-.18)/1.15); }
bool clipAxis(double origin,double delta,double low,double high,double& begin,double& end) {
    if (delta==0) return origin>=low && origin<=high;
    auto a=(low-origin)/delta, b=(high-origin)/delta;
    if (a>b) std::swap(a,b);
    begin=std::max(begin,a);
    end=std::min(end,b);
    return begin<=end;
}
bool overlaps(CellRect a,CellRect b) {
    return a.left<b.right && b.left<a.right && a.top<b.bottom && b.top<a.bottom;
}
}
SolarExplorer::SolarExplorer(const GeneratorParams& p)
    : params_(p),noise_(42),ramp_(p.ramp),stars_(skyCount,p.ramp),sky_(skyCount),
      tracks_(solar::count*orbitSteps),clock_(settings(p),reading(0,p.clockReference!=0)),day_(dayAt(0)) {
    target_.weights[p.focusBody]=p.galacticTarget ? 0. : 1.;
    target_.anchorPc=galactic::object(p.galacticTarget).centerPc;
    target_.systemKm=galactic::object(p.galacticTarget).systemKm;
    target_.target=p.galacticTarget;
    target_.follow=!p.galacticTarget && p.focusBody==solar::earth && p.satelliteGroup && p.focusSatellite ? 1. : 0.;
    target_.logKm=target_.follow ? p.logDistance : std::max(p.logDistance,p.galacticTarget ?
        galactic::minimumZoom(p.galacticTarget) : std::log10(1.65*solar::body(p.focusBody).radiusKm));
    target_.yaw=p.yaw; target_.pitch=p.pitch;
    start_=target_;
    if(p.satelliteGroup) loadSatellites(p);
    lines_.reserve(tracks_.size());
    for (int i=1;i<solar::count;++i)
        for (int j=0;j<orbitSteps;++j)
            tracks_[i*orbitSteps+j]=solar::orbitPoint(i,j*turn/orbitSteps);
    for (int j=0;j<orbitSteps;++j) anomalies_[j]={std::cos(j*turn/orbitSteps),std::sin(j*turn/orbitSteps)};
    for (unsigned i=0;i<skyCount;++i) {
        const double y=2*seededUnit(42,i,41)-1, angle=turn*seededUnit(42,i,42);
        const double plane=std::sqrt(1-y*y);
        sky_[i]=narrow({plane*std::cos(angle),y,plane*std::sin(angle)});
    }
}
size_t SolarExplorer::storage() {
    constexpr size_t farBudget=6*galactic::GalaxyField::atlasSide*galactic::GalaxyField::atlasSide+
        galactic::GalaxyField::maxCells*sizeof(galactic::GalaxyField::Pixel)+27*sizeof(StarRegion)+512*sizeof(VisibleStar);
    return farBudget+SurfaceNoise::bytes+skyCount*sizeof(universe::Vector)+PointFrame::storage(skyCount)+
           solar::count*orbitSteps*(sizeof(Vec)+sizeof(Segment));
}
double SolarExplorer::dayAt(double t) const { return clock_.at(reading(t,params_.realTime)); }
double SolarExplorer::currentDay(MediaTime t) const { return dayAt(seconds(t)); }
double SolarExplorer::overviewZoom() const {
    const auto size=world.mapPoint(world.last);
    return std::min(10.7,solar::systemZoom+std::log10(std::max(1.,size.y/size.x)));
}
SolarExplorer::View SolarExplorer::viewAt(double t) const {
    if (travelDuration_<=0 || t>=travelStart_+travelDuration_) return target_;
    const double progress=std::clamp((t-travelStart_)/travelDuration_,0.,1.);
    const double u=ease(progress);
    View v;
    double pan=u;
    v.logKm=std::lerp(start_.logKm,target_.logKm,u);
    if (cruiseLogKm_>0) {
        // Translate at the overview distance. Spend more of the flight on the leg
        // with more orders of magnitude to traverse, including a long approach to Earth.
        const double outward=std::abs(cruiseLogKm_-start_.logKm);
        const double inward=std::abs(cruiseLogKm_-target_.logKm);
        const bool galacticTrip=start_.target || target_.target;
        const double departure=galacticTrip && outward+inward>0. ?
            .18+.36*outward/(outward+inward) : .36;
        const double approach=departure+.28;
        pan=ease((progress-departure)/.28);
        v.logKm=progress<departure ? std::lerp(start_.logKm,cruiseLogKm_,ease(progress/departure))
            : std::lerp(cruiseLogKm_,target_.logKm,ease((progress-approach)/(1.-approach)));
        v.target=progress<approach ? start_.target : target_.target;
    } else {
        v.target=progress<.67 ? start_.target : target_.target;
    }
    for (int i=0;i<solar::count;++i) v.weights[i]=std::lerp(start_.weights[i],target_.weights[i],pan);
    // At destination use the exact parsec anchor before zooming down to local kilometres.
    v.anchorPc=pan==1. ? target_.anchorPc : start_.anchorPc+(target_.anchorPc-start_.anchorPc)*pan;
    v.systemKm=pan==1. ? target_.systemKm : start_.systemKm+(target_.systemKm-start_.systemKm)*pan;
    v.follow=std::lerp(start_.follow,target_.follow,pan);
    v.yaw=start_.yaw+u*std::remainder(target_.yaw-start_.yaw,360.);
    v.pitch=std::lerp(start_.pitch,target_.pitch,u);
    return v;
}
void SolarExplorer::update(const GeneratorParams& p,MediaTime time) {
    const auto t=seconds(time);
    if (settings(p)!=settings(params_)) {
        const auto instant=reading(t,p.realTime || params_.realTime || p.clockReference!=params_.clockReference);
        clock_.update(settings(p),instant);
        day_=clock_.at(instant);
    }
    if(p.satelliteGroup!=params_.satelliteGroup || p.satelliteRevision!=params_.satelliteRevision) loadSatellites(p);
    if (p.galacticTarget!=params_.galacticTarget || p.focusSatellite!=params_.focusSatellite || p.satelliteGroup!=params_.satelliteGroup || p.focusBody!=params_.focusBody || p.logDistance!=params_.logDistance ||
        p.yaw!=params_.yaw || p.pitch!=params_.pitch) {
        const bool scrolling=t<travelStart_+travelDuration_ && p.galacticTarget==params_.galacticTarget &&
            p.focusBody==params_.focusBody && p.focusSatellite==params_.focusSatellite && p.logDistance!=params_.logDistance &&
            std::abs(p.logDistance-params_.logDistance)<.7;
        start_=viewAt(t);
        startOffset_=shownOffset_;
        target_={};
        target_.weights[p.focusBody]=p.galacticTarget ? 0. : 1.;
        target_.anchorPc=galactic::object(p.galacticTarget).centerPc;
        target_.systemKm=galactic::object(p.galacticTarget).systemKm;
        target_.target=p.galacticTarget;
        target_.follow=!p.galacticTarget && p.focusBody==solar::earth && p.satelliteGroup && p.focusSatellite ? 1. : 0.;
        target_.logKm=target_.follow ? p.logDistance : std::max(p.logDistance,p.galacticTarget ?
            galactic::minimumZoom(p.galacticTarget) : std::log10(1.65*solar::body(p.focusBody).radiusKm));
        target_.yaw=p.yaw; target_.pitch=p.pitch;
        const auto pos=solar::positions(clock_.at(reading(t,p.realTime)));
        Vec offset{};
        for (int i=0;i<solar::count;++i) offset=offset+pos[i]*start_.weights[i];
        if(!p.galacticTarget) offset=offset-pos[p.focusBody];
        offset=offset+start_.systemKm-target_.systemKm;
        const double liftKm=galactic::Location{start_.anchorPc,offset}.relativeKm({target_.anchorPc,{}}).length();
        cruiseLogKm_=liftKm>1 ? std::max({start_.logKm,target_.logKm,std::log10(2*liftKm)}) : 0.;
        const bool flight=std::abs(target_.logKm-start_.logKm)>1;
        const double cruiseSeconds=3.+std::clamp((cruiseLogKm_-11.)*.34,0.,3.4);
        travelDuration_=(cruiseLogKm_>0 ? cruiseSeconds : scrolling ? .12 : flight ? 1.65 : .18)/p.cameraSpeed;
        travelStart_=t;
    }
    params_=p;
}
void SolarExplorer::steer(const solar::Navigation& camera,MediaTime time) {
    // Apply each drag increment across the current path so it cannot restart a focus flight.
    start_.yaw=std::remainder(start_.yaw+std::remainder(camera.yaw-target_.yaw,360.),360.);
    start_.pitch=std::clamp(start_.pitch+camera.pitch-target_.pitch,-85.,85.);
    target_.yaw=params_.yaw=camera.yaw;
    target_.pitch=params_.pitch=camera.pitch;
    if (camera.zoom==params_.logDistance) return;
    if (cruiseLogKm_>0 && seconds(time)<travelStart_+travelDuration_) {
        target_.logKm=params_.logDistance=camera.zoom;
        return;
    }
    auto params=params_;
    params.logDistance=camera.zoom;
    update(params,time);
    // Repeated wheel events must continue to catch up even when several decades are requested.
    travelDuration_=.12/params_.cameraSpeed;
}
void SolarExplorer::observerSite(std::optional<astro::ObserverSite> site) {
    if (site_==site) return;
    site_=site;
    horizonDay_.reset();
}
void SolarExplorer::sampleHorizon() {
    if (!horizonDay_ || *horizonDay_!=day_) {
        horizon_=astro::localSky(*site_,day_);
        horizonAxes_=astro::horizonAxes(*site_,day_);
        centerHorizontal_=horizonAxes_.horizontal(galactic::equatorial(galactic::centerRa,galactic::centerDec));
        horizonDay_=day_;
    }
    const auto size=world.mapPoint(world.last);
    horizonCenter_={world.first.x+size.x*.5,world.first.y+size.y*.5};
    horizonRadius_=std::min(size.x,size.y)*.41;
    localObjects_.fill({});
    const auto position=[&](astro::Horizontal h) -> std::optional<Point> {
        if (h.altitude<0.) return {};
        const auto r=horizonRadius_*(1.-h.altitude/(turn*.25));
        return Point{horizonCenter_.x+r*std::sin(h.azimuth),horizonCenter_.y-r*std::cos(h.azimuth)};
    };
    for (int id=0;id<solar::count;++id) {
        if (id!=solar::earth) localObjects_[id]=position((*horizon_)[id]);
    }
    localGalacticCenter_=position(centerHorizontal_);
}
std::optional<astro::ObserverSite> SolarExplorer::earthSurfaceAt(Point p) const {
    if (horizon_) return {};
    const auto& earth=discs_[solar::earth];
    if (!earth.visible || earth.radius<cellWidth*.7) return {};
    const auto hit=universe::sphereHit(earth.localEye,universe::ray(camera_,p),{},1);
    if (!hit) return {};
    const auto normal=earth::equatorial(hit->normal);
    const double lon=std::remainder(std::atan2(normal.x,-normal.z)-earth::greenwichRadians(astro::rotationDay(day_)),turn);
    return astro::ObserverSite{std::atan2(normal.y,std::hypot(normal.x,normal.z))/rad,lon/rad};
}
bool SolarExplorer::atSiteMarker(Point p) const {
    return siteMarker_ && std::hypot(p.x-siteMarker_->x,p.y-siteMarker_->y)<cellHeight*1.6;
}
std::optional<Point> SolarExplorer::project(Vec position,double& depth) const {
    return project(galactic::Location{{},position},depth);
}
std::optional<Point> SolarExplorer::project(galactic::Location position,double& depth) const {
    const auto d=position.relativeKm(origin_);
    depth=d.dot(wide(camera_.forward));
    if (depth<=1.) return {};
    const auto scale=camera_.focalLength/depth;
    return Point{camera_.principal.x+scale*d.dot(wide(camera_.right)),
                 camera_.principal.y-scale*d.dot(wide(camera_.up))};
}
bool SolarExplorer::animated(MediaTime time) const {
    return clock_.running(day_) ||
        (travelDuration_>0 && seconds(time)<travelStart_+travelDuration_);
}
void SolarExplorer::sample(MediaTime time) {
    const auto t=seconds(time);
    const auto stateStart=profilePhases ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    day_=dayAt(t);
    frame_=solar::statesAt(day_);
    if(profilePhases) stateMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-stateStart).count();
    siteMarker_.reset();
    if (site_ && params_.siteView==2) {
        sampleHorizon();
        return;
    }
    horizon_.reset();
    horizonDay_.reset();
    const auto& positions_=frame_.position;
    lunarTint_=frame_.source==solar::OrbitSource::horizons && astro::isLunarEventDay(day_);
    const auto view=viewAt(t);
    const auto observer=astro::planetSky(astro::PlanetObservation(params_.planetObservation),day_);
    shownTarget_=view.target;
    Vec focus{};
    for (int i=0;i<solar::count;++i) focus=focus+positions_[i]*view.weights[i];
    const double yaw=view.yaw*rad, pitch=view.pitch*rad;
    Vec outward{std::cos(pitch)*std::sin(yaw),std::sin(pitch),-std::cos(pitch)*std::cos(yaw)};
    distance_=std::pow(10.,view.logKm);
    if (observer) distance_=observer->saturn.length();
    if (params_.satelliteGroup) sampleSatellites(distance_);
    if (view.follow>0.) {
        const auto targetOffset=tracked_ ? satelliteAxes_->world(tracked_->km) : Vec{};
        double pan=1.;
        if(travelDuration_>0 && t<travelStart_+travelDuration_) {
            const auto progress=(t-travelStart_)/travelDuration_;
            pan=cruiseLogKm_>0 ? ease((progress-.36)/.28) : ease(progress);
        }
        shownOffset_=startOffset_*(1.-pan)+targetOffset*pan;
        focus=focus+shownOffset_;
        if(!tracked_) distance_=std::max(distance_,1.65*solar::body(solar::earth).radiusKm);
        const auto length=shownOffset_.length();
        if(length>1.) {
            // Keep the outside of the moving orbit in view throughout the focus transition.
            const auto up=shownOffset_*(1./length);
            const double horizontal=std::hypot(up.x,up.z);
            const Vec east=horizontal>1e-8 ? Vec{up.z/horizontal,0.,-up.x/horizontal} : Vec{1,0,0};
            const Vec north{up.y*east.z-up.z*east.y,up.z*east.x-up.x*east.z,up.x*east.y-up.y*east.x};
            const Vec radial=up*(.75+.23*std::sin(pitch))+(east*std::sin(yaw)+north*std::cos(yaw))*(.45*std::cos(pitch));
            const Vec direction=outward*(1.-view.follow)+radial*view.follow;
            if(direction.length()>1e-8) outward=direction*(1./direction.length());
        }
    } else shownOffset_={};
    if (site_ && params_.siteView==1 && t>=travelStart_+travelDuration_)
        outward=astro::eclipseSurfaceDirection({site_->latitude*rad,site_->longitude*rad},day_);
    origin_={view.anchorPc,view.systemKm+focus+outward*distance_};
    if (observer) origin_={{},positions_[solar::earth]};
    eye_=origin_.relativeKm({});
    const auto size=world.mapPoint(world.last);
    const auto forward=observer ? observer->forward : outward*(-1);
    const auto fov=observer ? observer->fieldOfViewDegrees : 48.;
    camera_=universe::lookAt({},narrow(forward),{world.first.x+.5*size.x,world.first.y+.5*size.y},
                             size.y/(2*std::tan(.5*fov*rad)));
    stars_.clear();
    const double backgroundScale=view.anchorPc.length()>0. ? std::max(view.logKm,std::log10(std::max(1.,eye_.length()))) : view.logKm;
    const double background=1.-ease((backgroundScale-10.7)/2.3);
    for (unsigned i=0;background>0 && i<sky_.size();++i) {
        // A direction at infinity has rotation but no solar-system scale parallax.
        auto p=universe::project(camera_,sky_[i]);
        if (p) stars_.put(*p,background*(.08+.19*seededUnit(42,i,44)));
    }
    const auto galacticStart=profilePhases ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    skyHits_={}; fieldStars_.clear(); systemDiscs_={};
    if(!observer && (view.logKm>10.7 || view.anchorPc.length()>0)) {
        galaxyExposure_=.16+.84*ease((view.logKm-13.25)/4.3);
        if(!galaxyField_) galaxyField_.emplace();
        galaxyField_->prepare(previewCoverage_.value_or(world),camera_,origin_,view.logKm,annotationScale_);
        skyHits_=galaxyField_->hits();
        prepareNeighborhood(view);
        prepareSystems(view);
    } else if(galaxyField_) {
        galaxyField_.reset();decltype(starRegions_){}.swap(starRegions_);
        decltype(fieldStars_){}.swap(fieldStars_);
    }
    if(profilePhases) galacticMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-galacticStart).count();
    const double spin=-earth::greenwichRadians(astro::rotationDay(day_));
    const double clouds=spin+std::remainder(day_,10.)*turn/10.;
    for (int i=0;i<solar::count;++i) {
        auto& d=discs_[i];
        d={}; d.id=i;
        if (observer && i!=solar::saturn &&
            (i!=solar::jupiter || params_.planetObservation!=int(astro::PlanetObservation::conjunction))) continue;
        if (view.logKm>10.7 && ((i!=solar::sun && camera_.focalLength*solar::body(i).axisKm/distance_<cellWidth*.65) ||
            (i==solar::sun && distance_>galactic::parsecKm*1200))) continue;
        const auto position=observer ? positions_[solar::earth]+(i==solar::saturn ? observer->saturn : observer->jupiter)
                                     : positions_[i];
        const auto center=project(position,d.depth);
        if (!center) continue;
        d.center=*center;
        const auto r=solar::body(i).radiusKm;
        d.radius=camera_.focalLength*r/d.depth;
        // Conservative perspective bound for the sphere and tilted rings off axis.
        const double extent=i==solar::saturn ? r*solar::ringOuter : r;
        const double slope=std::hypot(center->x-camera_.principal.x,center->y-camera_.principal.y)/camera_.focalLength;
        d.bound=camera_.focalLength*extent*(1+slope)/std::max(1.,d.depth-extent)+cellHeight;
        d.visible=center->x+d.bound>=world.first.x && center->x-d.bound<=world.last.x &&
                  center->y+d.bound>=world.first.y && center->y-d.bound<=world.last.y;
        d.localEye=narrow((eye_-position)*(1/r));
        if (!d.visible || d.radius<cellWidth*.7) continue;
        if (i!=solar::earth) d.orientation=solar::orientation(i,day_,positions_);
        d.light=solar::sunlight(positions_,i,i==solar::saturn ? solar::ringOuter : 1.);
        if (i==solar::moon && lunarTint_) d.light=astro::lunarEclipseLight(day_,d.light);
        d.detail=ease((d.radius/cellHeight-2.)/13.);
    }
    earth_={earth::equatorial(narrow(discs_[solar::earth].light.direction)),std::sin(spin),std::cos(spin),std::sin(clouds),std::cos(clouds),
            .85,params_.atmosphere,.06,1.,params_.nightLights ? params_.nightLightIntensity : 0.,
            std::sin(params_.twilightDegrees*rad),params_.cloudOcclusion,
            std::sqrt(double(cellWidth)*cellHeight)*earth::atlasWidth/(turn*camera_.focalLength)};
    auto& earthDisc=discs_[solar::earth];
    if (site_ && earthDisc.visible && earthDisc.radius>=cellWidth*.7) {
        const auto n=astro::eclipseSurfaceDirection({site_->latitude*rad,site_->longitude*rad},day_);
        const auto p=positions_[solar::earth]+n*solar::body(solar::earth).radiusKm;
        double depth{};
        if (n.dot(eye_-p)>0.) siteMarker_=project(p,depth);
    }
    eclipse_.reset();
    eclipseTrack_.clear();
    if (earthDisc.visible && earthDisc.radius>=cellWidth*.7 &&
        frame_.source==solar::OrbitSource::horizons && astro::isEclipseEventDay(day_)) {
        // The apparent model owns Earth shading on event dates, even before and after contact.
        earthDisc.light.count=0;
        eclipse_=astro::eclipseShadow(day_);
        if (params_.eclipseTrack) {
            const auto centre=positions_[solar::earth];
            const auto radius=solar::body(solar::earth).radiusKm;
            for (const auto location : astro::eclipseTrack(day_)) {
                const auto normal=astro::eclipseSurfaceDirection(location,day_);
                const auto point=centre+normal*radius;
                if (normal.dot(eye_-point)<=0.) continue;
                double depth{};
                if (const auto p=project(point,depth)) eclipseTrack_.push_back(*p);
            }
        }
    }
    std::iota(farFirst_.begin(),farFirst_.end(),0);
    std::ranges::sort(farFirst_,[&](int a,int b){ return discs_[a].depth>discs_[b].depth; });
    for (auto& d : discs_) {
        if (!d.visible) continue;
        for (const auto& near : discs_) {
            if (near.depth>=d.depth || !near.visible || near.radius<cellWidth*.7) continue;
            if (std::hypot(near.center.x-d.center.x,near.center.y-d.center.y)<=near.bound &&
                surface(near,d.center).ink) { d.coveredCenter=true; break; }
        }
    }
    if (observer) lines_.clear();
    else prepareTracks();
    prepareLabels();
    if(galaxyField_ && params_.bodyLabels) prepareSkyLabels();
    if(params_.satelliteGroup) projectSatellites();
}
std::string_view SolarExplorer::skyLabel(int id) const {
    const auto& obj=galactic::object(id);
    return obj.parent && id!=shownTarget_ ? "Modellwelt" : obj.name;
}
uint32_t SolarExplorer::skyLabelInk(int id) const {
    if(id==shownTarget_) return mixInk(galactic::object(id).color,0xeaf0ff,.56);
    if(galactic::object(id).parent) return 0x8293aa;
    return mixInk(galactic::object(id).color,0x263244,.20);
}
void SolarExplorer::prepareSkyLabels() {
    const auto visible=previewCoverage_.value_or(world);
    const auto labelTarget=shownTarget_;
    const double cw=cellWidth*annotationScale_,ch=cellHeight*annotationScale_;
    const auto place=[&](int id) {
        auto& hit=skyHits_[id];
        const bool selected=id==labelTarget;
        const auto* disc=systemDisc(id);
        const auto radius=disc ? disc->radius : std::hypot(hit.axisA.x,hit.axisA.y);
        if(!hit.id || (!selected && radius>5*cw) ||
           (!selected && galactic::object(id).parent && (!disc || disc->markerLight<.43)) ||
           hit.center.x<visible.first.x || hit.center.x>=visible.last.x ||
           hit.center.y<visible.first.y || hit.center.y>=visible.last.y) return;
        const double gap=disc ? std::max(radius*1.12,cw*.75) : std::clamp(radius*.37,cw*.6,cw*16.);
        const int right=int(std::ceil((hit.center.x+gap)/cw));
        const int left=int(std::floor((hit.center.x-gap)/cw));
        const int y=int(std::floor(hit.center.y/ch));
        const int length=int(skyLabel(id).size());
        constexpr int offsets[]{0,-1,1,-2,2};
        const auto placeIn=[&](unsigned slot) {
            const int dy=offsets[slot/2],x=slot%2 ? left-length : right;
            const CellRect box{x,y+dy,x+length,y+dy+1};
            if(box.left*cw<visible.first.x || box.right*cw>visible.last.x ||
               box.top*ch<visible.first.y || box.bottom*ch>visible.last.y) return false;
            if(previewCoverage_ && box.top*ch>visible.last.y-2*ch &&
               box.left*cw<visible.first.x+21*cw) return false;
            if(std::ranges::any_of(skyHits_,[&](const auto& other){
                if(other.label.width() && overlaps(other.label,box)) return true;
                if(!other.id || other.id==hit.id) return false;
                const double px=std::clamp(other.center.x,double(box.left)*cw,double(box.right)*cw);
                const double py=std::clamp(other.center.y,double(box.top)*ch,double(box.bottom)*ch);
                const auto* nearby=systemDisc(other.id-galactic::firstPick);
                return std::hypot(px-other.center.x,py-other.center.y)<std::max(.65*cw,nearby ? nearby->radius : 0.);
            }) || std::ranges::any_of(discs_,[&](const auto& d){return d.label.width() && overlaps(d.label,box);})) return false;
            hit.label=box;
            skyLabelSlots_[id]=uint8_t(slot);
            return true;
        };
        // Reuse the previous relative placement while it fits. This avoids
        // alternating sides as another label moves out of and back into range.
        const auto previous=skyLabelSlots_[id];
        if(placeIn(previous)) return;
        for(unsigned slot=0;slot<2*std::size(offsets);++slot)
            if(slot!=previous && placeIn(slot)) return;
    };
    if(labelTarget) place(labelTarget);
    for(int id=1;id<galactic::count;++id) if(id!=labelTarget) place(id);
}
void SolarExplorer::prepareTracks() {
    lines_.clear();
    if (!params_.orbitLines) return;
    // A reference section at the Voyager heliopause scale, in the ecliptic plane.
    const double helio=120*galactic::auKm;
    if(distance_>helio*1.1 && distance_<helio*18 && !params_.galacticTarget) {
        for(int j=0;j<orbitSteps;j+=2) {
            const auto a=anomalies_[j],b=anomalies_[j+1];
            double z{};
            auto first=project(Vec{helio*a.x,0,helio*a.y},z),last=project(Vec{helio*b.x,0,helio*b.y},z);
            if(first && last) lines_.push_back({*first,*last});
        }
    }
    for (int i=1;i<solar::count;++i) {
        const auto& b=solar::body(i);
        if (b.axisKm>3*distance_ || camera_.focalLength*b.axisKm/distance_<2*cellWidth) continue;
        const auto parent=frame_.position[b.parent];
        // Osculating guide at the selected instant. Resolve the orbital plane from r and v.
        Vec major{},minor{},center=parent;
        const bool jpl=frame_.source==solar::OrbitSource::horizons;
        if (jpl) {
            const Vec r=frame_.position[i]-parent, v=frame_.velocity[i]-frame_.velocity[b.parent];
            const double radius=r.length(), speed2=v.dot(v);
            constexpr double sunGM=132712440041.27942;
            constexpr double bodyGM[]{0.,22031.87,324858.59,398600.4355,4902.8001,42828.38,
                                      126712764.1,37940584.84,5794556.4,6836527.1};
            const double mu=(i==solar::moon ? bodyGM[solar::earth] : sunGM)+bodyGM[i];
            const double axis=1./(2./radius-speed2/mu);
            const Vec radial=r*(1./radius), transverse=v-radial*v.dot(radial);
            const Vec tangent=transverse*(1./transverse.length());
            const Vec eccentric=(r*(speed2-mu/radius)-v*r.dot(v))*(1./mu);
            const double e=eccentric.length();
            if (!(axis>0 && e<1)) continue;
            const Vec peri=e>1e-12 ? eccentric*(1./e) : radial;
            major=peri*axis;
            minor=(tangent*peri.dot(radial)-radial*peri.dot(tangent))*(axis*std::sqrt(1-e*e));
            center=center-major*e;
        }
        auto point=[&](int j) {
            return jpl ? center+major*anomalies_[j].x+minor*anomalies_[j].y : parent+tracks_[i*orbitSteps+j];
        };
        double z{};
        auto a=project(point(orbitSteps-1),z);
        for (int j=0;j<orbitSteps;++j) {
            const auto next=project(point(j),z);
            if (a && next) {
                const double dx=next->x-a->x, dy=next->y-a->y;
                double lo=0,hi=1;
                if (clipAxis(a->x,dx,world.first.x,world.last.x,lo,hi) &&
                    clipAxis(a->y,dy,world.first.y,world.last.y,lo,hi))
                    lines_.push_back({{a->x+dx*lo,a->y+dy*lo},{a->x+dx*hi,a->y+dy*hi}});
            }
            a=next;
        }
    }
}
void SolarExplorer::prepareLabels() {
    if (!params_.bodyLabels) return;
    const double cw=cellWidth*annotationScale_, ch=cellHeight*annotationScale_;
    std::array<CellRect,solar::count> used{};
    int labels=0;
    // Reserve names in catalogue order, with the Sun and inner planets first.
    for (auto& d : discs_) {
        if (!d.visible || d.coveredCenter || d.radius>2*cellHeight || d.depth>6*distance_) continue;
        if (d.center.x<world.first.x || d.center.x>=world.last.x ||
            d.center.y<world.first.y || d.center.y>=world.last.y) continue;
        const auto& parent=discs_[solar::earth];
        if (d.id==solar::moon && parent.visible &&
            std::hypot(d.center.x-parent.center.x,d.center.y-parent.center.y)<cw*1.5) continue;
        const auto cx=int(std::floor(d.center.x/cw)), cy=int(std::floor(d.center.y/ch));
        const int width=int(solar::body(d.id).label.size());
        const int offset=std::max(1,int(std::ceil(d.radius/cw)));
        for (auto [dx,dy] : {std::pair{offset+1,0},{-offset-width,0},{1,-2},{1,2},{-width,-2},{-width,2}}) {
            CellRect box{cx+dx,cy+dy,cx+dx+width,cy+dy+1};
            if (box.left*cw<world.first.x || box.right*cw>world.last.x ||
                box.top*ch<world.first.y || box.bottom*ch>world.last.y) continue;
            bool blocked=false;
            for (int j=0;j<labels;++j)
                blocked|=overlaps(used[j],{box.left-1,box.top,box.right+1,box.bottom});
            for (const auto& other : discs_) {
                if (!other.visible) continue;
                const auto px=std::clamp(other.center.x,double(box.left)*cw,double(box.right)*cw);
                const auto py=std::clamp(other.center.y,double(box.top)*ch,double(box.bottom)*ch);
                blocked|=std::hypot(px-other.center.x,py-other.center.y)<std::max(other.radius,cw*.7);
            }
            if (!blocked) { used[labels++]=d.label=box; break; }
        }
    }
}
SurfaceSample SolarExplorer::surface(const Disc& d,Point p) const {
    const auto ray=universe::ray(camera_,p);
    const auto hit=universe::sphereHit(d.localEye,ray,{},1);
    if(d.id>=solar::count) return hit ? systemSurface(d,*hit,ray) : SurfaceSample{};
    if (d.id==solar::earth) {
        if (!hit) return {};
        const auto normal=earth::equatorial(hit->normal);
        const auto direction=earth::equatorial(ray);
        if (!eclipse_ && !d.light.count) return earthSample(noise_,ramp_,earth_,{normal,hit->distance},direction);
        auto shaded=earth_;
        if (eclipse_) {
            // Same east longitude and geodetic latitude as the Earth texture, expressed in ITRS.
            shaded.sunVisibility=eclipse_->visibleFraction({
                -normal.x*earth_.bodySin-normal.z*earth_.bodyCos,
                normal.x*earth_.bodyCos-normal.z*earth_.bodySin,normal.y});
        } else shaded.sunVisibility=solar::visibility(d.light,wide(hit->normal));
        return earthSample(noise_,ramp_,shaded,{normal,hit->distance},direction);
    }
    const auto direction=wide(ray);
    SurfaceSample sphere{};
    if (hit) {
        const auto n=wide(hit->normal);
        const auto mu=n.dot(d.light.direction);
        const auto view=std::clamp(-n.dot(direction),0.,1.);
        double visible=mu>-.15 ? solar::visibility(d.light,n) : 1.;
        if (d.id==solar::saturn && mu>-.05)
            visible*=solar::ringTransmission(n,d.orientation.north,d.light.direction,d.light.angularRadius);
        sphere=solar::planetSurface(d.id,noise_,ramp_,d.orientation.local(n),mu,view,
                                   d.detail,d.radius,d.light.exposure,visible);
        if (lunarTint_ && d.id==solar::moon && visible<.12) {
            // Readable umbra in the glyph palette. No atmospheric colour calculation.
            const auto tint=ease(1.-visible/.12)*std::max(0.,mu);
            sphere.ink=mixInk(sphere.ink,0xb86c50,.76*tint);
            sphere.level=std::max(sphere.level,ramp_.level(.62*tint));
        }
    }
    if (d.id==solar::saturn) {
        const auto pole=d.orientation.north;
        const auto rings=solar::ringHit(wide(d.localEye),direction,pole);
        if (rings && (!hit || rings->distance<hit->distance)) {
            const double projection=std::max(.16,std::abs(pole.dot(direction)));
            const double footprint=std::clamp(.33*cellHeight/(d.radius*projection),.002,.115);
            if (rings->radius <= solar::ringOuter+footprint)
                return solar::ringSurface(ramp_,d.light,pole,direction,*rings,
                                         solar::ringBand(rings->radius,footprint),sphere);
        }
    }
    return sphere;
}
Tile SolarExplorer::tile(const Grid& grid,Scratch& scratch) const {
    auto result=stars_.tile(grid,scratch);
    if (horizon_) std::ranges::fill(scratch.cells,GlyphId{});
    scratch.ink.assign(scratch.cells.size(),0);
    result.ink=scratch.ink;
    result.groupColors=true;
    const auto area=result.world;
    const auto put=[&](int x,int y,GlyphId ch,uint32_t color) {
        if (x<area.left || x>=area.right || y<area.top || y>=area.bottom) return;
        auto i=size_t(y-area.top)*result.stride+size_t(x-area.left);
        scratch.cells[i]=ch; scratch.ink[i]=color;
    };
    if (horizon_) {
        const auto x=horizonCenter_.x, y=horizonCenter_.y, r=horizonRadius_;
        const auto stamp=[&](Point p,char glyph,uint32_t ink) {
            put(int(std::floor(p.x/cellWidth)),int(std::floor(p.y/cellHeight)),glyphId(glyph),ink);
        };
        const int left=std::max(area.left,int(std::floor((x-r)/cellWidth)));
        const int right=std::min(area.right,int(std::ceil((x+r)/cellWidth)));
        const int top=std::max(area.top,int(std::floor((y-r)/cellHeight)));
        const int bottom=std::min(area.bottom,int(std::ceil((y+r)/cellHeight)));
        for (int row=top;row<bottom;++row) for (int col=left;col<right;++col) {
            const double east=((col+.5)*cellWidth-x)/r, north=(y-(row+.5)*cellHeight)/r;
            const double d=std::hypot(east,north);
            if (d>=1.) continue;
            const double lateral=d>0. ? std::sin(d*turn*.25)/d : turn*.25;
            const auto ray=horizonAxes_.zenith*std::cos(d*turn*.25)+
                (horizonAxes_.east*east+horizonAxes_.north*north)*lateral;
            const auto pixel=galactic::GalaxyField::milkyWaySky(ray);
            const double l=pixel.level/255., grain=seededUnit(207,uint32_t(col),uint32_t(row));
            if (grain<l*.72) put(col,row,ramp_[ramp_.level(l*.45)],galactic::populationColor(pixel.population,grain));
        }
        const int steps=std::clamp(int(turn*r/cellWidth),120,1600);
        for (int i=0;i<steps;++i) {
            const auto theta=i*turn/steps;
            stamp({x+r*std::cos(theta),y+r*std::sin(theta)},'.',0x7f9fa9);
        }
        stamp({x,y-r},'N',0x9bd5dc);
        stamp({x+r,y},'O',0x9bd5dc);
        stamp({x,y+r},'S',0x9bd5dc);
        stamp({x-r,y},'W',0x9bd5dc);
        for (int id=0;id<solar::count;++id) if (const auto p=localObjects_[id]) {
            if (id!=params_.focusBody) stamp(*p,'*',solar::body(id).color);
        }
        if (const auto p=localObjects_[params_.focusBody])
            stamp(*p,'@',solar::body(params_.focusBody).color);
        if (localGalacticCenter_ && params_.galacticTarget==galactic::galacticCenter)
            stamp(*localGalacticCenter_,'+',0xf3c491);
        return result;
    }
    if(galaxyField_) {
        const double diffuse=1.-ease((galaxyExposure_-.16)/.69);
        const double rampStep=1./double(params_.ramp.size()-1);
        for(int y=area.top;y<area.bottom;++y) for(int x=area.left;x<area.right;++x) {
            const auto pixel=galaxyField_->at(x,y);
            if(!pixel.level || scratch.cells[size_t(y-area.top)*result.stride+x-area.left]) continue;
            const double luminance=pixel.level/255.;
            if (pixel.milk) {
                const double grain=seededUnit(613,uint32_t(x),uint32_t(y));
                const double light=luminance*(.72+.28*galaxyExposure_);
                const auto level=ramp_.level(light+(.5-grain)*rampStep*.98);
                if (level && grain<std::min(.91,light*2.5))
                    put(x,y,ramp_[level],galactic::populationColor(pixel.population,grain));
                continue;
            }
            const bool volume=pixel.population<galactic::GalaxyField::distantPopulation;
            const double foreground=volume ? diffuse : 0.;
            // Sparse, low-contrast coverage follows the sampled light even below the
            // first ramp step. Quantizing uniform faint light to dots creates a hard contour.
            const double grain=volume ? seededUnit(613,uint32_t(x),uint32_t(y)) : .5;
            if(foreground>0. && grain>std::lerp(1.,.32*luminance*luminance,foreground)) continue;
            const double intensity=volume ? luminance*galaxyExposure_+(.5-grain)*rampStep*.72 : luminance;
            const auto level=ramp_.level(std::max(intensity,.065*foreground));
            if(level) {
                const auto color=galactic::populationColor(pixel.population,grain);
                put(x,y,ramp_[level],mixInk(color,0x0b141e,foreground*.78));
            }
        }
    }
    for(const auto& star:fieldStars_) put(star.x,star.y,star.glyph,star.color);
    for(int i=1;i<galactic::count;++i) {
        const auto& hit=skyHits_[i];
        if(!hit.id || annotationScale_>1) continue;
        const auto& obj=galactic::object(i);
        if (hit.center.x<world.first.x || hit.center.x>=world.last.x || hit.center.y<world.first.y || hit.center.y>=world.last.y) continue;
        if(i<galactic::proxima && std::hypot(hit.axisA.x,hit.axisA.y)<2*cellWidth) {
            put(int(std::floor(hit.center.x/cellWidth)),int(std::floor(hit.center.y/cellHeight)),glyphId('+'),obj.color);
        }
        if(hit.label.width()) {
            int x=hit.label.left;
            for(char ch:skyLabel(i)) put(x++,hit.label.top,glyphId(ch),skyLabelInk(i));
        }
    }
    for (const auto& [a,b] : lines_) {
        const double x=a.x/cellWidth,y=a.y/cellHeight,dx=(b.x-a.x)/cellWidth,dy=(b.y-a.y)/cellHeight;
        double lo=0,hi=1;
        if (!clipAxis(x,dx,area.left,area.right,lo,hi) || !clipAxis(y,dy,area.top,area.bottom,lo,hi)) continue;
        const double n=std::max(1.,std::ceil(std::max(std::abs(dx),std::abs(dy))));
        for (auto j=std::ceil(lo*n);j<=std::floor(hi*n);++j)
            put(int(std::floor(x+dx*j/n)),int(std::floor(y+dy*j/n)),
                glyphId(annotationScale_>1 ? '+' : '.'),0x50657b);
    }
    const auto drawDisc=[&](const Disc& d) {
        if (!d.visible) return;
        const auto [x,y]=d.center;
        const auto* system=d.id>=solar::count ? &galactic::object(d.id-solar::count) : nullptr;
        const bool stellar=system && system->material==galactic::Material::stellar;
        if (!stellar && d.radius<cellWidth*.7) {
            if (x>=double(area.left)*cellWidth && x<double(area.right)*cellWidth &&
                y>=double(area.top)*cellHeight && y<double(area.bottom)*cellHeight) {
                if(system) {
                    if(annotationScale_<=1 || !skyHits_[d.id-solar::count].id) {
                        const auto level=ramp_.level(d.markerLight);
                        if(level) put(int(std::floor(x/cellWidth)),int(std::floor(y/cellHeight)),ramp_[level],
                            mixInk(0x161b29,system->color,.2+.8*d.markerLight));
                    }
                    return;
                }
                put(int(std::floor(x/cellWidth)),int(std::floor(y/cellHeight)),
                    glyphId(d.id==solar::sun ? '@' : d.depth>6*distance_ ? '.' : '*'),solar::body(d.id).color);
            }
            return;
        }
        const int left=int(std::clamp(std::floor((x-d.bound)/cellWidth),double(area.left),double(area.right)));
        const int right=int(std::clamp(std::ceil((x+d.bound)/cellWidth),double(area.left),double(area.right)));
        const int top=int(std::clamp(std::floor((y-d.bound)/cellHeight),double(area.top),double(area.bottom)));
        const int bottom=int(std::clamp(std::ceil((y+d.bound)/cellHeight),double(area.top),double(area.bottom)));
        const auto inner=std::max(0.,d.radius-cellHeight*.75), outer=d.radius+cellHeight*.75;
        const auto innerSquared=inner*inner, outerSquared=outer*outer;
        for (int row=top;row<bottom;++row) for (int col=left;col<right;++col) {
            const Point p{(col+.5)*cellWidth,(row+.5)*cellHeight};
            const double dx=p.x-x, dy=p.y-y;
            const double squared=dx*dx+dy*dy;
            const bool edge=(inner==0. || squared>innerSquared) && squared<outerSquared;
            bool covered=false;
            if (edge) {
                const auto i=size_t(row-area.top)*result.stride+size_t(col-area.left);
                unsigned level=0, hits=0;
                uint32_t ink=0;
                for (double sy : {-.25,.25}) for (double sx : {-.25,.25}) {
                    auto s=surface(d,{p.x+sx*cellWidth,p.y+sy*cellHeight});
                    if (s.ink) { level+=s.level; ink=mixInk(ink,s.ink,1./++hits); }
                }
                if (hits) { scratch.cells[i]=ramp_[GlyphId((level+2)/4)]; scratch.ink[i]=ink; }
                covered=hits>0;
            } else {
                auto s=surface(d,p);
                if (s.ink) put(col,row,ramp_[s.level],s.ink);
                covered=s.ink!=0;
            }
            if(stellar && !covered && squared<1.38*d.radius*d.radius) {
                const double rim=ease((1.175-std::sqrt(squared)/d.radius)/.19);
                const auto level=ramp_.level(.37*rim);
                const auto i=size_t(row-area.top)*result.stride+size_t(col-area.left);
                if(level && !scratch.cells[i]) put(col,row,ramp_[level],mixInk(0x1b2028,system->color,.46*rim));
            }
        }
        if(stellar && (annotationScale_<=1 || !skyHits_[d.id-solar::count].id)) {
            const double visibility=stellarMarker(d.radius)*d.markerLight;
            const auto level=ramp_.level(visibility);
            const int col=int(std::floor(x/cellWidth)),row=int(std::floor(y/cellHeight));
            if(level && col>=area.left && col<area.right && row>=area.top && row<area.bottom) {
                const auto i=size_t(row-area.top)*result.stride+size_t(col-area.left);
                const auto markerColor=mixInk(0x111c29,system->color,.4+.6*visibility);
                if(d.radius<cellWidth*.7 || scratch.cells[i]==0)
                    put(col,row,ramp_[level],markerColor);
            }
        }
    };
    for (const auto& d : systemDiscs_) if(d.visible) drawDisc(d);
    for (int id : farFirst_) drawDisc(discs_[id]);
    for (const auto p : eclipseTrack_)
        put(int(std::floor(p.x/cellWidth)),int(std::floor(p.y/cellHeight)),glyphId('.'),0x75b9ad);
    if (siteMarker_) {
        const int x=int(std::floor(siteMarker_->x/cellWidth)),y=int(std::floor(siteMarker_->y/cellHeight));
        put(x,y,glyphId('+'),0x9fffe8);
    }
    if (markers_) {
        for(const auto& [a,b]:satelliteLines_) {
            const double dx=(b.x-a.x)/cellWidth,dy=(b.y-a.y)/cellHeight;
            const int n=std::max(1,int(std::ceil(std::max(std::abs(dx),std::abs(dy)))));
            for(int j=0;j<=n;++j)
                put(int(std::floor(a.x/cellWidth+dx*j/n)),int(std::floor(a.y/cellHeight+dy*j/n)),glyphId(annotationScale_>1 ? '+' : '.'),0x73999a);
        }
        if(annotationScale_<=1) for(const auto& m:*markers_) {
            const int x=int(std::floor(m.center.x/cellWidth)),y=int(std::floor(m.center.y/cellHeight));
            put(x,y,glyphId(m.norad==params_.focusSatellite || m.norad==sat::issId ? '@' : '+'),m.color);
            if(params_.bodyLabels && m.norad==sat::issId) {
                int col=x+1;
                for(char ch:std::string_view("ISS")) put(col++,y,glyphId(ch),m.color);
            }
        }
    }
    if (annotationScale_>1) return result;
    for (const auto& d : discs_) {
        if (!d.label.width()) continue;
        int x=d.label.left;
        for (char ch : solar::body(d.id).label) put(x++,d.label.top,glyphId(ch),solar::body(d.id).color);
    }
    return result;
}
size_t SolarExplorer::captions(const Projection& projection,std::span<GlyphCaption> output) const {
    if (horizon_) {
        if (annotationScale_<=1 || output.size()<solar::count+4) return 0;
        size_t used=0;
        const float scale=float(annotationScale_*projection.calibration.scale);
        const int first=params_.focusBody;
        const auto add=[&](int id) {
            const auto point=localObjects_[id];
            if (!point) return;
            for (size_t i=0;i<used;++i) {
                const auto other=projection.toWorld(output[i].baseline);
                if (std::abs(point->y-other.y)<cellHeight*annotationScale_ &&
                    std::abs(point->x-other.x)<10*cellWidth*annotationScale_) return;
            }
            const auto p=projection.toNative({point->x+cellWidth,point->y-cellHeight*.5});
            output[used++]={solar::body(id).label,p,scale,solar::body(id).color};
        };
        add(first);
        for (int id=0;id<solar::count;++id) if (id!=first) add(id);
        const auto x=horizonCenter_.x, y=horizonCenter_.y;
        const auto r=horizonRadius_+cellHeight*annotationScale_*.9;
        const std::array<std::pair<std::string_view,Point>,4> compass{{
            {"N",{x,y-r}}, {"O",{x+r,y}}, {"S",{x,y+r}}, {"W",{x-r,y}}
        }};
        for (const auto& [glyph,point] : compass)
            output[used++]={glyph,projection.toNative({point.x-cellWidth*annotationScale_*.5,
                point.y+cellHeight*annotationScale_*.35}),scale,0xb7dfe2};
        return used;
    }
    if (annotationScale_<=1 || output.size()<2*solar::count) return 0;
    const double cw=cellWidth*annotationScale_, ch=cellHeight*annotationScale_;
    const float scale=float(annotationScale_*projection.calibration.scale);
    size_t used=0;
    if (siteMarker_ && output.size()>2*solar::count)
        output[used++]={"+",projection.toNative({siteMarker_->x-cw*.5,siteMarker_->y+ch*.35}),scale,0x9fffe8};
    for (int id : farFirst_) {
        const auto& d=discs_[id];
        if (!d.visible || d.coveredCenter || d.depth>6*distance_) continue;
        const auto& b=solar::body(id);
        if (d.radius<cw*.38 && d.center.x>=world.first.x && d.center.x<world.last.x &&
            d.center.y>=world.first.y && d.center.y<world.last.y) {
            output[used++]={id==solar::sun ? "@" : "*",
                projection.toNative({d.center.x-cw*.40,d.center.y+ch*.26}),scale,b.color};
        }
        if (d.label.width()) output[used++]={b.label,projection.toNative({d.label.left*cw,(d.label.top+.75)*ch}),
                                             scale,b.color};
    }
    for(int id=1;id<galactic::count && used<output.size();++id) {
        const auto& hit=skyHits_[id];
        if(!hit.id || hit.center.x<world.first.x || hit.center.x>=world.last.x || hit.center.y<world.first.y || hit.center.y>=world.last.y) continue;
        const auto& obj=galactic::object(id);
        const auto* disc=systemDisc(id);
        if(disc) {
            const bool stellar=obj.material==galactic::Material::stellar;
            const double blend=stellar ? stellarMarker(disc->radius) : disc->radius<cellWidth*.7 ? 1. : 0.;
            if(blend>.035) {
                const double brightness=disc->markerLight*blend;
                const double white=id==galactic::sirius ? .70 : id==galactic::proxima || id==galactic::barnard ? .22 : .39;
                const auto ink=mixInk(0x111c29,mixInk(obj.color,0xf2f7ff,stellar ? white : 0.),brightness);
                output[used++]={stellar || disc->markerLight>.65 ? "*" : ".",
                    projection.toNative({hit.center.x-.4*cw,hit.center.y+.26*ch}),scale,ink};
            }
        }
        else if(!disc && std::hypot(hit.axisA.x,hit.axisA.y)<2*cw)
            output[used++]={"+",projection.toNative({hit.center.x-.4*cw,hit.center.y+.26*ch}),scale,obj.color};
        if(hit.label.width() && used<output.size())
            output[used++]={skyLabel(id),projection.toNative({hit.label.left*cw,(hit.label.top+.75)*ch}),scale,skyLabelInk(id)};
    }
    if(markers_) for(const auto& m:*markers_) {
        if(used==output.size()) break;
        const bool highlight=m.norad==params_.focusSatellite || m.norad==sat::issId;
        output[used++]={highlight ? "@" : "+",projection.toNative({m.center.x-.4*cw,m.center.y+.26*ch}),scale,m.color};
        if(params_.bodyLabels && m.norad==sat::issId && used<output.size())
            output[used++]={"ISS",projection.toNative({m.center.x+.7*cw,m.center.y+.26*ch}),scale,m.color};
    }
    return used;
}
solar::PickingFrame SolarExplorer::picking() const {
    if (horizon_) {
        solar::PickingFrame frame{camera_,{},annotationScale_};
        for (int id=0;id<solar::count;++id) if (const auto p=localObjects_[id]) {
            frame.bodies[id].center=*p;
            frame.bodies[id].visible=frame.bodies[id].marker=true;
        }
        if (localGalacticCenter_) frame.sky[galactic::galacticCenter]={
            *localGalacticCenter_,{cellWidth*annotationScale_,0},{0,cellHeight*annotationScale_},
            galactic::object(galactic::galacticCenter).centerPc.length()*galactic::parsecKm,
            galactic::pickId(galactic::galacticCenter)};
        return frame;
    }
    solar::PickingFrame frame{camera_,{},annotationScale_,markers_};
    frame.sky=skyHits_;
    for (const auto& d : discs_) {
        const bool inside=d.center.x>=world.first.x && d.center.x<world.last.x &&
                          d.center.y>=world.first.y && d.center.y<world.last.y;
        const bool caption=annotationScale_>1 && d.depth<=6*distance_ && d.radius<cellWidth*annotationScale_*.38;
        const bool marker=inside && !d.coveredCenter && (d.radius<cellWidth*.7 || caption);
        frame.bodies[d.id]={d.center,d.label,d.localEye,d.orientation.north,d.depth,d.radius,d.bound,d.visible,marker};
    }
    return frame;
}
}
