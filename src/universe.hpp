#pragma once
#include "core.hpp"

namespace paper::universe {
struct Vector { float x, y, z; };
struct Camera {
    Vector eye, right, up, forward;
    Point principal;
    double focalLength;
};
struct Hit { Vector normal; double distance; };

Camera lookAt(Vector eye, Vector target, Point principal, double focalLength);
Camera orbit(WorldBox, double framingX, double fovDegrees, double distance, double angle);
Vector ray(const Camera&, Point);
std::optional<Point> project(const Camera&, Vector);
std::optional<Hit> sphereHit(Vector eye, Vector direction, Vector center, float radius);
double dot(Vector, Vector);
}
