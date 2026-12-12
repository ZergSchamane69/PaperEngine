#pragma once
#include "earth_material.hpp"
#include "planetary_lighting.hpp"

namespace paper::solar {
inline constexpr double ringOuter=136780./58232.;
struct RingHit { Vec point; double distance, radius; };
std::optional<RingHit> ringHit(Vec eye,Vec direction,Vec pole);
struct RingBand { double opacity; uint32_t color; };
RingBand ringBand(double radius,double footprint);
double ringTransmission(Vec point,Vec pole,Vec sunlight,double angularRadius);
SurfaceSample planetSurface(int id,const SurfaceNoise&,const AsciiRamp&,Vec localNormal,
                            double mu,double viewCosine,double detail,double apparentRadius,
                            double exposure,double sunVisibility);
SurfaceSample ringSurface(const AsciiRamp&,const Sunlight&,Vec pole,Vec ray,
                          const RingHit&,RingBand,SurfaceSample behind);
}
