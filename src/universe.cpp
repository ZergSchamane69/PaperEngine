#include "universe.hpp"
#include <DirectXCollision.h>
#include <cmath>
#include <numbers>

namespace paper::universe {
namespace {
using namespace DirectX;
XMVECTOR load(Vector v) { return XMVectorSet(v.x,v.y,v.z,0); }
Vector save(FXMVECTOR v) {
    XMFLOAT3 out;
    XMStoreFloat3(&out,v);
    return {out.x,out.y,out.z};
}
}

Camera lookAt(Vector eye,Vector target,Point principal,double focalLength) {
    const auto forward = XMVector3Normalize(XMVectorSubtract(load(target),load(eye)));
    const auto upHint = std::abs(XMVectorGetY(forward))>.999f
        ? XMVectorSet(0,0,1,0) : XMVectorSet(0,1,0,0);
    const auto right = XMVector3Normalize(XMVector3Cross(upHint,forward));
    return {eye,save(right),save(XMVector3Cross(forward,right)),save(forward),principal,focalLength};
}

Camera orbit(WorldBox world,double framingX,double fovDegrees,double distance,double angle) {
    constexpr double tilt = 8*std::numbers::pi/180;
    const Vector eye{float(distance*std::cos(tilt)*std::sin(angle)),float(distance*std::sin(tilt)),
                     float(-distance*std::cos(tilt)*std::cos(angle))};
    const auto size = world.mapPoint(world.last);
    return lookAt(eye,{}, {world.first.x+framingX*size.x,world.first.y+.58*size.y},
                  size.y/(2*std::tan(fovDegrees*std::numbers::pi/360)));
}

Vector ray(const Camera& camera,Point screen) {
    const auto horizontal = float((screen.x-camera.principal.x)/camera.focalLength);
    const auto vertical = float((camera.principal.y-screen.y)/camera.focalLength);
    auto direction = XMVectorMultiplyAdd(XMVectorReplicate(horizontal),load(camera.right),load(camera.forward));
    direction = XMVectorMultiplyAdd(XMVectorReplicate(vertical),load(camera.up),direction);
    return save(XMVector3Normalize(direction));
}

std::optional<Point> project(const Camera& camera,Vector point) {
    const auto delta = XMVectorSubtract(load(point),load(camera.eye));
    const double z = XMVectorGetX(XMVector3Dot(delta,load(camera.forward)));
    if (!(z>=.05 && z<=80)) return {};
    const double scale = camera.focalLength/z;
    return Point{camera.principal.x+scale*XMVectorGetX(XMVector3Dot(delta,load(camera.right))),
                 camera.principal.y-scale*XMVectorGetX(XMVector3Dot(delta,load(camera.up)))};
}

std::optional<Hit> sphereHit(Vector eye,Vector direction,Vector center,float radius) {
    // At great range the float sphere test subtracts nearly equal squared
    // distances. Resolve the perpendicular displacement in double instead.
    const double limit=1024.*radius;
    if (std::abs(double(eye.x)-center.x)>limit || std::abs(double(eye.y)-center.y)>limit ||
        std::abs(double(eye.z)-center.z)>limit) {
        const double x=double(eye.x)-center.x, y=double(eye.y)-center.y, z=double(eye.z)-center.z;
        const double length=std::sqrt(double(direction.x)*direction.x+double(direction.y)*direction.y+
                                      double(direction.z)*direction.z);
        const double dx=direction.x/length, dy=direction.y/length, dz=direction.z/length;
        const double along=-(x*dx+y*dy+z*dz);
        if (!(along>0.)) return {};
        const double px=x+along*dx, py=y+along*dy, pz=z+along*dz;
        const double remaining=double(radius)*radius-(px*px+py*py+pz*pz);
        if (remaining<0.) return {};
        const double offset=std::sqrt(remaining);
        return Hit{{float((px-offset*dx)/radius),float((py-offset*dy)/radius),
                    float((pz-offset*dz)/radius)},along-offset};
    }
    const BoundingSphere sphere{{center.x,center.y,center.z},radius};
    float distance{};
    if (!sphere.Intersects(load(eye),load(direction),distance) || !(distance>0)) return {};
    const auto relativeEye = XMVectorSubtract(load(eye),load(center));
    const auto relativeHit = XMVectorMultiplyAdd(XMVectorReplicate(distance),load(direction),relativeEye);
    return Hit{save(XMVector3Normalize(relativeHit)),distance};
}

double dot(Vector a,Vector b) { return XMVectorGetX(XMVector3Dot(load(a),load(b))); }
}
