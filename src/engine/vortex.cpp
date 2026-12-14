#include "procedural.hpp"
#include <algorithm>
#include <cmath>

namespace paper {
namespace {
constexpr double shadowRadius = .225;
constexpr double outerRadius = 1.28;
double fade(double edge) {
    const auto t = std::clamp(edge,0.,1.);
    return t*t*(3-2*t);
}
double ridge(double value,double center,double width) {
    return fade(1-std::abs(value-center)/width);
}
double diskLight(double x,double y,double warp,double phase,double drift,double distortion,
                 double turbulence,double density) {
    // A shallow, tilted sheet. The front edge curves down as it approaches the silhouette.
    const double height = y-.064*x;
    const double front = fade((height+.015)*23);
    const double plane = (height-front*.047*warp)/(.27+.057*distortion);
    const double r2 = x*x+plane*plane;
    if (r2<.055 || r2>outerRadius*outerRadius) return 0.;

    const double r = std::sqrt(r2);
    const double angle = std::atan2(plane,x);
    // The inner matter advects faster. The phase is unwrapped so the shear never jumps on a turn.
    const double flow = angle-phase*(.43+.58/(.28+r2));
    const double eddy = std::sin(3*flow+13*r+drift*.68);
    const double knots = std::sin(7*flow-8*r+drift*.37);
    const double dust = std::sin(12*flow+19*r+knots*.54);
    const double winding = std::sin(29*density*r-3*flow+turbulence*(.96*eddy+.44*knots)+drift*.45);
    const double thread = fade((winding+.21)*.79);
    const double brokenFilament = fade((dust+.45)*.89);
    const double innerHeat = fade((.73-r)*1.88);
    const double outerEdge = 1.07+.11*eddy+.07*turbulence*knots;
    const double body = fade((r-.235)*17)*fade((outerEdge-r)*3.6);
    const double nearSide = .27+.73*fade(.49+.56*x-.16*plane);
    const double visibility = .34+.66*front;
    const double filament = (.20+.75*thread)*(.72+.28*brokenFilament);
    return body*nearSide*visibility*(.41*innerHeat+.89*filament);
}
double bentLight(double x,double y,double rho,double phase,double drift,double strength) {
    if (strength==0 || rho>.64) return 0.;
    const double upper = fade((.045-y)*11);
    const double angle = std::atan2(y,x);
    const double moving = .67+.33*std::sin(angle*5-phase*.87+drift*.48);
    // The back of the disk appears above the shadow. The smaller underside is partly obscured.
    const double lift = .327+.024*std::sin(2*angle+.8)-.015*x;
    const double back = ridge(rho,lift,.062)*upper*(.24+.51*moving)*fade((y+.48)*13);
    const double underside = ridge(rho,.297+.014*std::sin(3*angle),.042)*
        (1-upper)*(.18+.26*moving);
    const double far = ridge(rho,.422+.027*std::sin(3*angle-.7),.049)*upper*
        fade((-.08-y)*6)*(.19+.30*moving);
    const double photonRim = ridge(rho,shadowRadius+.021,.028)*
        (.21+.37*moving)*(.64+.36*upper);
    const double veil = .085*ridge(rho,.37,.24)*(.53+.47*moving);
    return strength*(back+underside+far+photonRim+veil);
}
}

Vortex::Vortex(const GeneratorParams& p) : rotation_(p.rotation), ramp_(p.ramp) { update(p,{}); }
void Vortex::update(const GeneratorParams& p,MediaTime time) {
    if (rotation_!=p.rotation) {
        const double seconds = std::chrono::duration<double>(time).count();
        angleAtAnchor_ += (seconds-anchorTime_)*rotation_;
        anchorTime_ = seconds;
        rotation_ = p.rotation;
    }
    radius_ = p.radius;
    distortion_ = p.distortion;
    density_ = p.ringDensity;
    brightness_ = p.brightness;
    turbulence_ = p.vortexTurbulence;
    lensing_ = p.lensingStrength;
    ramp_ = AsciiRamp(p.ramp);
}
void Vortex::sample(MediaTime time) {
    const double seconds = std::chrono::duration<double>(time).count();
    phase_ = angleAtAnchor_+(seconds-anchorTime_)*rotation_;
    drift_ = std::sin(phase_*.159)*1.3+std::sin(phase_*.067+.4)*.74;
}
Tile Vortex::tile(const Grid& grid,Scratch& scratch) const {
    scratch.cells.resize(cellCount(grid.cols,grid.rows));
    std::ranges::fill(scratch.cells,GlyphId{});
    const auto area = cellBounds(grid);
    const auto size = world.mapPoint(world.last);
    const double cx = world.first.x+size.x*.465, cy = world.first.y+size.y*.59;
    const double scale = std::min(size.x,size.y)*radius_*std::clamp(size.x/size.y,1.,1.8);
    const double heightScale = std::min(scale,size.y*.52);
    // World units are shared across all monitor tiles, including the physical gaps.
    const int left = std::max(area.left,int(std::floor((cx-outerRadius*scale)/cellWidth)));
    const int right = std::min(area.right,int(std::ceil((cx+outerRadius*scale)/cellWidth)));
    const int top = std::max(area.top,int(std::floor((cy-.66*heightScale)/cellHeight)));
    const int bottom = std::min(area.bottom,int(std::ceil((cy+.63*heightScale)/cellHeight)));
    for (int row=top;row<bottom;++row) {
        const double y = ((double(row)+.5)*cellHeight-cy)/heightScale;
        auto* dest = scratch.cells.data()+size_t(row-grid.firstY)*grid.cols;
        for (int col=left;col<right;++col) {
            const double x = ((double(col)+.5)*cellWidth-cx)/scale;
            const double by = (y-.057*x)/1.06;
            const double rho2 = x*x+by*by;
            if (rho2<=shadowRadius*shadowRadius) continue;

            const double warp = fade((.58-std::abs(x))*2.4);
            const double edge = fade((rho2-shadowRadius*shadowRadius)*152);
            const double primary = diskLight(x,y,warp,phase_,drift_,distortion_,turbulence_,density_);
            const double lensed = rho2<.64*.64 ? bentLight(x,by,std::sqrt(rho2),phase_,drift_,lensing_) : 0.;
            const double light = edge*(primary+lensed*(1-.46*primary));
            dest[col-grid.firstX] = ramp_[ramp_.level(light*brightness_*1.28)];
        }
    }
    return {area,scratch.cells,size_t(grid.cols)};
}
}
