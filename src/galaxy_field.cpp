#include "galaxy_field.hpp"
#include <algorithm>
#include <numbers>

namespace paper::galactic {
namespace {
constexpr int N=GalaxyField::atlasSide;
constexpr double pi=std::numbers::pi;
constexpr unsigned shadeSteps=32;
constexpr double barAngle=.46, discHalfHeight=.044;
const double barCos=std::cos(barAngle), barSin=std::sin(barAngle);
Vec wide(universe::Vector a) { return {a.x,a.y,a.z}; }
Vec unit(Vec a) { return a*(1./a.length()); }
Vec cross(Vec a,Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
double smooth(double x) { x=std::clamp(x,0.,1.);return x*x*(3.-2.*x); }
struct Disc {
    int id;
    Vec major,minor,pole;
    double thickness;
};
Disc inclined(int id,double ra,double dec,double angle,double inclination) {
    const Vec east=equatorial(ra+90,0),north=equatorial(ra,dec+90);
    const double pa=angle*pi/180.,inc=inclination*pi/180.;
    const Vec major=north*std::cos(pa)+east*std::sin(pa);
    const Vec minor=(east*std::cos(pa)-north*std::sin(pa))*std::cos(inc)+equatorial(ra,dec)*std::sin(inc);
    return {id,major,minor,unit(cross(major,minor)),id==andromeda ? .042 : .065};
}
const auto& discs() {
    static const auto list=[] {
        const auto& [major,minor,pole]=milkyWayAxes();
        return std::array{Disc{milkyWay,major,minor,pole,discHalfHeight},
            inclined(andromeda,10.685,41.269,38,77),inclined(triangulum,23.462,30.660,23,54)};
    }();
    return list;
}
// Smooth seeded spatial noise; the same disc coordinates always describe the same cloud.
double noise(int seed,double x,double y) {
    const int ix=int(std::floor(x)),iy=int(std::floor(y));
    const auto value=[&](int a,int b) {
        uint32_t h=uint32_t(a)*0x9e3779b9u ^ uint32_t(b)*0x85ebca6bu ^ uint32_t(seed);
        h^=h>>16; h*=0x7feb352du; h^=h>>15;
        return double(h&65535)/65535.;
    };
    return std::lerp(std::lerp(value(ix,iy),value(ix+1,iy),smooth(x-ix)),
                     std::lerp(value(ix,iy+1),value(ix+1,iy+1),smooth(x-ix)),smooth(y-iy));
}
Vec milkyLocal(Vec world) {
    const auto& [x,y,z]=milkyWayAxes();
    return {world.dot(x),world.dot(y),world.dot(z)};
}
double milkyExposure(Vec eye) {
    // Exposure adapts to path length smoothly as the observer enters the luminous disc.
    return std::lerp(.27,1.,smooth((std::hypot(eye.x,eye.y,eye.z*2.)-.23)/.78));
}
}

const std::vector<GalaxyField::Matter>& GalaxyField::milkyWayAtlas() {
    static const auto result=[] {
        std::vector<Matter> grid(N*N);
        for (int j=0;j<N;++j) for (int i=0;i<N;++i) {
            const double x=2.*i/(N-1)-1., y=2.*j/(N-1)-1., r=std::hypot(x,y);
            if (r>=1.) continue;
            const double theta=std::atan2(y,x);
            const double broad=noise(309,8*x,8*y), small=noise(67,36*x,36*y);
            const double edge=smooth((.94+.045*std::cos(theta-.6)-r)/.19);
            const double disc=std::exp(-1.3*r)*edge;
            double arms=0., lanes=0.;
            for (int arm=0;arm<4;++arm) {
                constexpr double phases[]{0.,pi,1.31,4.76}, ends[]{1.04,.93,.84,.99};
                constexpr double pitch[]{2.85,3.35,2.38,3.63}, weight[]{1.,.80,.43,.38};
                const double middle=barAngle+phases[arm]+pitch[arm]*std::log(std::max(.15,r)/.26)
                    +.14*std::sin(12*r+arm)+.28*(broad-.5);
                const double fromArm=r*std::remainder(theta-middle,2*pi);
                const double width=.032+.027*r;
                const double reach=smooth((r-(arm<2 ? .14 : .28))/.13)*smooth((ends[arm]-r)/.20);
                const double gaps=.18+.82*smooth((.48*broad+.52*small-.21)/.52);
                const double offset=(fromArm-.019)/(.018+.012*r);
                arms+=weight[arm]*reach*gaps*std::exp(-.65*fromArm*fromArm/(width*width));
                lanes+=reach*std::exp(-offset*offset)*(.22+.78*small);
            }
            const double bx=x*barCos+y*barSin, by=y*barCos-x*barSin;
            const double ends=smooth((.31-std::abs(bx))/.12);
            const double bar=.57*ends*std::exp(-230*by*by)*(.72+.28*broad);
            const double light=disc*(.014+.025*broad+1.65*arms)+bar;
            const double dust=edge*(.085*broad*small+.57*lanes+
                .28*ends*std::exp(-650*(by-.023)*(by-.023))*broad);
            grid[j*N+i]={uint8_t(255*std::clamp(light,0.,1.)+.5),uint8_t(255*std::clamp(dust,0.,1.)+.5)};
        }
        return grid;
    }();
    return result;
}

void GalaxyField::makeAtlas(std::vector<Matter>& grid,int id) {
    grid.resize(N*N);
    const bool ringed=id==andromeda;
    for(int y=0;y<N;++y) for(int x=0;x<N;++x) {
        const double u=2.*x/(N-1)-1.,v=2.*y/(N-1)-1.,r=std::hypot(u,v);
        const double cloud=noise(19*id,7*u,7*v), knots=noise(73*id,32*u,32*v);
        const double angle=std::atan2(v,u);
        const double winding=angle-(ringed ? 3.15 : 2.45)*std::log((.18+r)/.40);
        const double phase=2*winding+1.05*(cloud-.5);
        const double arm=std::pow(.5+.5*std::cos(phase),3.);
        const double spur=std::pow(.5-.5*std::cos(phase+.38),5.);
        const double lane=std::pow(.5+.5*std::cos(phase-.84),8.);
        const double edge=smooth((1.-r)/.19);
        const double disc=std::exp(-(ringed ? 2.9 : 1.95)*r)*edge;
        const double clusters=.58+.55*cloud+.22*knots+.9*std::pow(knots,5.);
        const double bandRadius=.57+.045*std::sin(angle-.54)+.038*std::cos(2*angle);
        const double band=ringed ? std::exp(-105*std::pow(r-bandRadius,2)) : 0.;
        const double ringDust=ringed ? std::exp(-360*std::pow(r-bandRadius+.067,2))+
            .62*std::exp(-300*std::pow(r-.37-.025*std::cos(angle),2)) : 0.;
        const double mainArms=ringed ? 1.05 : 2.55;
        double light=disc*(.2+(arm+.22*spur)*mainArms*smooth((r-.10)/.17))*clusters;
        light+=.38*band*clusters*edge;
        const double dust=edge*smooth((r-.12)/.12)*(.47*lane*(.45+cloud)+.72*ringDust*(.30+.7*cloud));
        grid[y*N+x]={uint8_t(255*std::clamp(light,0.,1.)+.5),uint8_t(255*std::clamp(dust,0.,1.)+.5)};
    }
}

GalaxyField::Pixel GalaxyField::milkyRay(Vec eye,Vec ray,double exposure,size_t* samples) {
    const Vec e{eye.x,eye.y,eye.z/discHalfHeight};
    const Vec v{ray.x,ray.y,ray.z/discHalfHeight};
    const double squared=v.dot(v), mid=-e.dot(v)/squared;
    const Vec nearest=e+v*mid;
    const double crossSection=(1.-nearest.dot(nearest))/squared;
    const double raySquared=ray.dot(ray);
    const double centre=std::max(0.,-eye.dot(ray)/raySquared);
    double light=0., transmission=1., coreTransmission=1.;
    if (crossSection>0.) {
        const double half=std::sqrt(crossSection), near=std::max(0.,mid-half);
        const double step=(mid+half-near)/maxSteps;
        if (step>0.) {
            if (samples) *samples+=maxSteps;
            const double length=step*std::sqrt(raySquared);
            const auto& atlas=milkyWayAtlas();
            const Vec stride=v*step;
            Vec p=e+v*(near+.5*step);
            for (int i=0;i<maxSteps;++i) {
                const double u=(p.x+1.)*(N-1)*.5, w=(p.y+1.)*(N-1)*.5;
                const int ix=std::clamp(int(u),0,N-2), iy=std::clamp(int(w),0,N-2);
                const double fx=std::clamp(u-ix,0.,1.), fy=std::clamp(w-iy,0.,1.);
                const auto* row=atlas.data()+iy*N+ix;
                const auto mix=[&](uint8_t Matter::* channel) {
                    const double a=row[0].*channel+fx*(row[1].*channel-row[0].*channel);
                    const double b=row[N].*channel+fx*(row[N+1].*channel-row[N].*channel);
                    return (a+fy*(b-a))*(1./255.);
                };
                const double z=std::max(0.,1.-std::abs(p.z));
                const double layer=z*z;
                light+=transmission*mix(&Matter::light)*layer;
                transmission/=1.+62.*length*mix(&Matter::dust)*layer*layer;
                if (near+(i+.5)*step<centre) coreTransmission=transmission;
                p=p+stride;
            }
            light*=length*50.;
        }
    }
    const auto shape=[](Vec p) {
        const double x=p.x*barCos+p.y*barSin, y=p.y*barCos-p.x*barSin;
        return Vec{x*.64,y*1.45,p.z*1.39};
    };
    const auto be=shape(eye), bv=shape(ray);
    const double t=std::max(0.,-be.dot(bv)/bv.dot(bv));
    const auto p=be+bv*t;
    const double r2=p.dot(p);
    const double bulb=r2<.066 ? (1.15/(1.+667.*r2)+.32/(1.+115.*r2))*
        smooth((.066-r2)/.063)*coreTransmission*(.64+.36*noise(87,41*p.x,53*p.y+38*p.z)) : 0.;
    const double total=light*exposure+bulb;
    const double brightness=total/(.48+total);
    const double warmth=6.9*bulb/(.07+total)+1.08*(1.-transmission);
    return {uint8_t(255*brightness),uint8_t(std::clamp(warmth,0.,7.)*shadeSteps+.5),true};
}

GalaxyField::Pixel GalaxyField::milkyWaySky(Vec direction) {
    // Wrapped longitude, latitude, and the same rays from the Sun as the exterior passes.
    constexpr int width=192,height=97;
    static const auto sky=[] {
        std::array<Pixel,width*height> pixels{};
        const auto eye=milkyLocal(object(milkyWay).centerPc*(-1./object(milkyWay).radiusPc));
        const double exposure=milkyExposure(eye);
        for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
            const double b=pi*(double(y)/(height-1)-.5), l=2*pi*x/width;
            pixels[y*width+x]=milkyRay(eye,{std::cos(b)*std::cos(l),std::cos(b)*std::sin(l),std::sin(b)},exposure);
        }
        return pixels;
    }();
    const auto p=milkyLocal(direction);
    const double x=width*(std::atan2(p.y,p.x)/(2*pi)+1.);
    const double y=(height-1)*(std::atan2(p.z,std::hypot(p.x,p.y))/pi+.5);
    const int ix=int(x)%width, iy=std::clamp(int(y),0,height-2);
    const auto interp=[&](uint8_t Pixel::* member) {
        return uint8_t(std::lerp(std::lerp(sky[iy*width+ix].*member,sky[iy*width+(ix+1)%width].*member,x-std::floor(x)),
                                 std::lerp(sky[(iy+1)*width+ix].*member,sky[(iy+1)*width+(ix+1)%width].*member,x-std::floor(x)),y-iy));
    };
    return {interp(&Pixel::level),interp(&Pixel::population),true};
}
std::array<double,2> GalaxyField::sample(const std::vector<Matter>& atlas,double x,double y) {
    x=std::clamp((x+1.)*(N-1)*.5,0.,double(N-1));y=std::clamp((y+1.)*(N-1)*.5,0.,double(N-1));
    const int i=std::min(int(x),N-2),j=std::min(int(y),N-2);
    const auto channel=[&](uint8_t Matter::* value){
        return std::lerp(std::lerp(double(atlas[j*N+i].*value),double(atlas[j*N+i+1].*value),x-i),
                         std::lerp(double(atlas[(j+1)*N+i].*value),double(atlas[(j+1)*N+i+1].*value),x-i),y-j)/255.;
    };
    return {channel(&Matter::light),channel(&Matter::dust)};
}

void GalaxyField::prepareDeepSky(const universe::Camera& cam,Location eye,double fade,int rows) {
    if(fade<=0.) return;
    // Two distant shells keep the background tied to the scene when the camera travels.
    static const auto background=[] {
        std::array<Vec,960> points{};
        for(unsigned i=0;i<points.size();++i) {
            const double z=2*seededUnit(591,i,1)-1;
            const double angle=2*pi*seededUnit(591,i,2);
            const double plane=std::sqrt(1-z*z);
            const double distance=i%3==0 ? 9.e6 : 35.e6;
            points[i]=Vec{plane*std::cos(angle),z,plane*std::sin(angle)}*distance;
        }
        return points;
    }();
    const Vec eyePc=eye.pc+eye.km*(1./parsecKm);
    for(unsigned i=0;i<background.size();++i) {
        const Vec offset=background[i]-eyePc;
        const double depth=offset.dot(wide(cam.forward));
        if(depth<=0.) continue;
        const double scale=cam.focalLength/depth;
        const double sx=cam.principal.x+scale*offset.dot(wide(cam.right));
        const double sy=cam.principal.y-scale*offset.dot(wide(cam.up));
        const double x=(sx/cellWidth-area_.left)/step_,y=(sy/cellHeight-area_.top)/step_;
        if(x<0 || y<0 || x>=stride_ || y>=rows) continue;
        const bool closer=i%3==0;
        const double light=seededUnit(591,i,3);
        const unsigned level=unsigned(fade*(closer ? 28.+29*light*light : 16.+17*light));
        auto& pixel=pixels_[int(y)*stride_+int(x)];
        if(level>pixel.level) pixel={uint8_t(level),closer ? nearerPopulation : distantPopulation};
    }
}
uint32_t populationColor(unsigned n,double grain) {
    // Keep actual brush colors bounded so the renderer can batch sparse glyphs.
    // The finer cached tone selects neighboring palette colors via stable dithering.
    constexpr unsigned batchStep=shadeSteps/2;
    static const auto colors=[] {
        constexpr uint32_t anchors[]{0x748eaf,0x9ab3cf,0xb6c4d7,0xd8cbbc,0xe4c49b,0xf3d3a9,0xffe2bc,0xffebce};
        std::array<uint32_t,15> values{};
        for(unsigned i=0;i<values.size();++i) {
            const auto lower=i/2,upper=std::min(lower+1,7u);
            values[i]=mixInk(anchors[lower],anchors[upper],i%2*.5);
        }
        return values;
    }();
    if(n>=GalaxyField::distantPopulation) return n==GalaxyField::nearerPopulation ? 0x7d7486 : 0x4c5c74;
    constexpr uint32_t nebula[]{0x84759c,0xa383a8,0xb382a6,0xcba0b6,0xdbb6c4,0xc5cce0,0xe5dce2,0xf5ebf5};
    if(n>=240 && n<248) return nebula[n-240];
    const unsigned color=n/batchStep+unsigned(grain*batchStep<n%batchStep);
    return colors[std::min(color,unsigned(colors.size()-1))];
}
void GalaxyField::prepareOrion(const universe::Camera& cam,Location eye,double fade,int rows) {
    const auto& nebula=object(orion);
    constexpr double radius=6.2;
    const Vec forward=wide(cam.forward),right=wide(cam.right),up=wide(cam.up);
    const Vec delta=Location{nebula.centerPc,{}}.relativeKm(eye)*(1./parsecKm);
    const double range=delta.length(),depth=delta.dot(forward);
    const double visibility=fade*smooth((360.-range)/270.);
    if(depth<=radius || visibility<=0.) return;
    const Point center{cam.principal.x+cam.focalLength*delta.dot(right)/depth,
                       cam.principal.y-cam.focalLength*delta.dot(up)/depth};
    const double bound=cam.focalLength*radius*(1.+std::hypot(delta.dot(right),delta.dot(up))/depth)/(depth-radius);
    const auto index=[&](double v,double unit,int origin,int end){
        return int(std::clamp(std::floor((v/unit-origin)/step_),0.,double(end)));
    };
    const int left=index(center.x-bound,cellWidth,area_.left,stride_),top=index(center.y-bound,cellHeight,area_.top,rows);
    const int endX=index(center.x+bound+step_*cellWidth,cellWidth,area_.left,stride_);
    const int endY=index(center.y+bound+step_*cellHeight,cellHeight,area_.top,rows);
    if (left>=endX || top>=endY) return;
    const Vec cloudAxis=unit(nebula.centerPc);
    const Vec cloudUp=unit(cross(cloudAxis,{1,0,0}));
    const Vec cloudEast=cross(cloudUp,cloudAxis);
    if (range<150. && cam.focalLength*radius/depth>2.*cellWidth)
        hits_[orion]={center,{bound*.58,0},{0,bound*.58},depth*parsecKm,pickId(orion)};
    for (int y=top;y<endY;++y) for (int x=left;x<endX;++x) {
        const double sx=((area_.left+(x+.5)*step_)*cellWidth-cam.principal.x)/cam.focalLength;
        const double sy=(cam.principal.y-(area_.top+(y+.5)*step_)*cellHeight)/cam.focalLength;
        const Vec ray=forward+right*sx+up*sy;
        const double t=delta.dot(ray)/ray.dot(ray);
        const Vec closest=(ray*t-delta)*(1./radius);
        const double d2=closest.dot(closest);
        if (d2>=1.) continue;
        // A hollow, off-centre cavity and broken ridges in fixed cloud coordinates.
        const double a=closest.dot(cloudEast),b=closest.dot(cloudUp),c=closest.dot(cloudAxis);
        const double radial=std::hypot(1.05*a,.81*b);
        const double grain=noise(102,6*a+4*c,7*b-2*c), wisps=noise(264,17*a-10*c,13*b);
        const double edge=smooth((1.-d2)/.46);
        const double cavity=radial-.32-.17*a-.17*grain;
        const double wall=std::exp(-42.*cavity*cavity);
        const double dark=std::exp(-116.*(a-.15-.38*b)*(a-.15-.38*b))*smooth((b+.36)/.39);
        const double core=std::exp(-19.*((a+.18)*(a+.18)+(b+.07)*(b+.07)+.6*c*c));
        const double light=visibility*edge*(.47*wall*(.22+.78*wisps)*(1.-.85*dark)+.62*core+.12*grain);
        auto& pixel=pixels_[y*stride_+x];
        const auto level=uint8_t(255*std::clamp(light,0.,1.));
        if (level>pixel.level) pixel={level,uint8_t(240+int(std::clamp(3.*grain+5.*core,0.,7.))),true};
    }
}
void GalaxyField::prepare(WorldBox world,const universe::Camera& cam,Location eye,double logKm,double annotation) {
    const Rect bounds{int(std::floor(world.first.x/cellWidth)),int(std::floor(world.first.y/cellHeight)),
                      int(std::ceil(world.last.x/cellWidth)),int(std::ceil(world.last.y/cellHeight))};
    const double solarDistanceLog=std::log10(std::max(1.,eye.relativeKm({}).length()));
    const double fade=smooth((std::max(logKm,solarDistanceLog)-10.7)/2.);
    const double deepFade=smooth((solarDistanceLog-16.4)/2.0);
    // At system scale, kilometres of travel are far below any texel in the galactic atlas.
    constexpr double atlasToleranceKm=.025*parsecKm;
    if(step_ && area_==bounds && lastCamera_.focalLength==cam.focalLength &&
       lastCamera_.principal.x==cam.principal.x && lastCamera_.principal.y==cam.principal.y &&
       (wide(lastCamera_.forward)-wide(cam.forward)).length()<1e-8 &&
       (wide(lastCamera_.right)-wide(cam.right)).length()<1e-8 &&
       eye.relativeKm(lastEye_).length()<atlasToleranceKm &&
       std::abs(lastFade_-fade)<1e-5 && std::abs(lastDeepFade_-deepFade)<1e-5 && lastAnnotation_==annotation) {
        stats_.reused=true; return;
    }
    lastEye_=eye;lastFade_=fade;lastDeepFade_=deepFade;lastCamera_=cam;lastAnnotation_=annotation;
    area_=bounds;
    step_=1;
    auto ceilDiv=[](int n,int d){return (n+d-1)/d;};
    while(int64_t(ceilDiv(bounds.width(),step_))*ceilDiv(bounds.height(),step_)>maxCells) ++step_;
    stride_=ceilDiv(area_.width(),step_);
    const int rows=ceilDiv(area_.height(),step_);
    pixels_.assign(size_t(rows)*stride_,{});
    hits_={};stats_={pixels_.size()};
    prepareDeepSky(cam,eye,deepFade,rows);
    const Vec forward=wide(cam.forward),right=wide(cam.right),up=wide(cam.up);
    for(size_t index=0;index<discs().size();++index) {
        const auto& d=discs()[index];
        const auto& obj=object(d.id);
        const Vec toCenter=Location{obj.centerPc,{}}.relativeKm(eye)*(1./parsecKm);
        const double depth=toCenter.dot(forward),radius=obj.radiusPc;
        if(depth<=-radius) continue;
        const double horizontal=toCenter.dot(right),vertical=toCenter.dot(up);
        const double xSlope=std::max(std::abs(world.first.x-cam.principal.x),std::abs(world.last.x-cam.principal.x))/cam.focalLength;
        const double ySlope=std::max(std::abs(world.first.y-cam.principal.y),std::abs(world.last.y-cam.principal.y))/cam.focalLength;
        if(std::abs(horizontal)>depth*xSlope+radius*std::hypot(1.,xSlope) ||
           std::abs(vertical)>depth*ySlope+radius*std::hypot(1.,ySlope)) continue;
        const Vec eyeNorm=toCenter*(-1./radius);
        const Vec local{eyeNorm.dot(d.major),eyeNorm.dot(d.minor),eyeNorm.dot(d.pole)};
        int left=0,top=0,endX=stride_,endY=rows;
        if(depth>radius*1.04) {
            const Point center{cam.principal.x+cam.focalLength*horizontal/depth,cam.principal.y-cam.focalLength*vertical/depth};
            const double projected=cam.focalLength*radius/depth;
            const auto axis=[&](Vec v){return Point{projected*(v.dot(right)-horizontal/depth*v.dot(forward)),
                                                    -projected*(v.dot(up)-vertical/depth*v.dot(forward))};};
            auto a=axis(d.major),b=axis(d.minor);
            // Give unresolved cores a pickable footprint independent of physical size.
            if(std::abs(a.x*b.y-a.y*b.x)<cellWidth*cellHeight*annotation*annotation) {
                a={cellWidth*annotation,0}; b={0,cellHeight*annotation};
            }
            hits_[d.id]={center,a,b,depth*parsecKm,pickId(d.id)};
            const double bound=cam.focalLength*radius*(1.+std::hypot(horizontal,vertical)/depth)/(depth-radius);
            const auto limit=[](double t,int maximum){return int(std::clamp(t,0.,double(maximum)));};
            left=limit(std::floor(((center.x-bound)/cellWidth-area_.left)/step_),stride_);
            endX=limit(std::ceil(((center.x+bound)/cellWidth-area_.left)/step_),stride_);
            top=limit(std::floor(((center.y-bound)/cellHeight-area_.top)/step_),rows);
            endY=limit(std::ceil(((center.y+bound)/cellHeight-area_.top)/step_),rows);
        }
        auto& atlas=atlases_[index];
        if(d.id!=milkyWay && atlas.empty()) makeAtlas(atlas,d.id);
        const double exposure=d.id==milkyWay ? milkyExposure(local) : 1.;
        if (d.id==milkyWay) stats_.atlasBytes+=milkyWayAtlas().size()*sizeof(Matter);
        const double flat=1./d.thickness;
        const Vec e{local.x,local.y,local.z*flat};
        // Ray is parameterised by forward depth in disc radii. Its norm need not equal one.
        for(int y=top;y<endY;++y) for(int x=left;x<endX;++x) {
            const double sx=((area_.left+(x+.5)*step_)*cellWidth-cam.principal.x)/cam.focalLength;
            const double sy=(cam.principal.y-(area_.top+(y+.5)*step_)*cellHeight)/cam.focalLength;
            const Vec ray=forward+right*sx+up*sy;
            if (d.id==milkyWay) {
                auto light=milkyRay(local,{ray.dot(d.major),ray.dot(d.minor),ray.dot(d.pole)},exposure,&stats_.raySamples);
                light.level=uint8_t(fade*light.level);
                auto& out=pixels_[y*stride_+x];
                if (light.level>out.level) out=light;
                continue;
            }
            const Vec v{ray.dot(d.major),ray.dot(d.minor),ray.dot(d.pole)*flat};
            const double aa=v.dot(v),ab=e.dot(v),mid=-ab/aa;
            const Vec closest=e+v*mid;
            const double h=(1.-closest.dot(closest))/aa;
            const double bulbDepth=std::max(0.,-eyeNorm.dot(ray)/ray.dot(ray));
            double light=0., transmission=1., coreTransmission=1.;
            if(h>0.) {
                const double half=std::sqrt(h),lo=std::max(0.,mid-half),hi=mid+half;
                if(hi>lo) {
                    const double ds=(hi-lo)/maxSteps;
                    const double path=ds*ray.length();
                    for(int i=0;i<maxSteps;++i) {
                        const double t=lo+(i+.5)*ds;
                        const Vec p=e+v*t;
                        const double z=std::max(0.,1.-std::abs(p.z));
                        const auto [emission,dust]=sample(atlas,p.x,p.y);
                        const double midplane=z*z;
                        const double absorb=(d.id==andromeda ? 48. : 34.)*path*dust*midplane*midplane;
                        light+=transmission*emission*z*(.35+.65*z);
                        transmission/=1.+absorb;
                        if(t<bulbDepth) coreTransmission=transmission;
                    }
                    stats_.raySamples+=maxSteps;
                    light*=path*24.;
                }
            }
            const Vec core=eyeNorm+ray*bulbDepth;
            const double verticalCore=core.dot(d.pole);
            const double r2=core.dot(core)+2.4*verticalCore*verticalCore;
            const double strength=d.id==triangulum ? .45 : d.id==andromeda ? 2.8 : 1.75;
            const double bulge=r2<.20 ? strength/(1.+154*r2)*smooth((.20-r2)/.15)*coreTransmission : 0.;
            const double total=light+bulge;
            if(total<.016) continue;
            const double intensity=fade*total/((d.id==andromeda ? .31 : .39)+total);
            const auto brightness=uint8_t(255*intensity);
            auto& out=pixels_[y*stride_+x];
            const double warmth=7.*bulge/(.09+total)+1.85*(1.-transmission)+(d.id==andromeda ? .38 : 0.);
            if(brightness>out.level) out={brightness,uint8_t(std::clamp(warmth,0.,7.)*shadeSteps+.5)};
        }
    }
    prepareOrion(cam,eye,fade,rows);
    if (lastEye_.relativeKm({object(galacticCenter).centerPc,{}}).length()<2500.*parsecKm) {
        const auto delta=Location{object(galacticCenter).centerPc,{}}.relativeKm(eye);
        const double depth=delta.dot(forward);
        if (depth>0.) {
            const Point center{cam.principal.x+cam.focalLength*delta.dot(right)/depth,
                               cam.principal.y-cam.focalLength*delta.dot(up)/depth};
            hits_[galacticCenter]={center,{cellWidth*annotation,0},{0,cellHeight*annotation},depth,pickId(galacticCenter)};
        }
    }
    for(const auto& a:atlases_) stats_.atlasBytes+=a.size()*sizeof(Matter);
}
GalaxyField::Pixel GalaxyField::at(int x,int y) const {
    if(!step_ || x<area_.left || y<area_.top || x>=area_.right || y>=area_.bottom) return {};
    return pixels_[((y-area_.top)/step_)*stride_+(x-area_.left)/step_];
}
}
