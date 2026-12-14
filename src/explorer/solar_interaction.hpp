#pragma once
#include "rendering/planetary_material.hpp"
#include "galactic.hpp"
#include <memory>

namespace paper::solar {
struct PickBody {
    Point center{};
    CellRect label{};
    universe::Vector localEye{};
    Vec pole{};
    double depth{}, radius{}, bound{};
    bool visible{}, marker{};
};
struct SatelliteMarker { Point center; double depth; int norad; uint32_t color; };
struct SkyHit {
    Point center{}, axisA{}, axisB{}; // Screen-space ellipse of a projected galaxy or star.
    double depth{};
    int id{};
    CellRect label{};
};
struct PickingFrame {
    universe::Camera camera{};
    std::array<PickBody,count> bodies{};
    double annotationScale=1.;
    std::shared_ptr<const std::vector<SatelliteMarker>> satellites;
    std::array<SkyHit,galactic::count> sky{};
    int pick(Point world) const;
};

struct Navigation {
    int focus{};
    double zoom{}, yaw{}, pitch{}, speed=1.;
    void target(int id,bool overview,double overviewZoom);
    void returnToEarth();
    void wheel(double detents);
    void drag(Point delta); // Continuous pixels in the caller's navigation space.
};
struct PointerDrag {
    std::optional<Point> down;
    Point last{};
    bool dragging{};
    void begin(Point point) { down=last=point; dragging=false; }
    std::optional<Point> move(Point point,Point threshold);
    bool click(Point point,Point threshold) const;
    void cancel() { down.reset(); dragging=false; }
};
}

