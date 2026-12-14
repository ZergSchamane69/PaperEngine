#pragma once
#include "eclipse_science.hpp"
#include "rendering/planetary_lighting.hpp"
#include <span>

namespace paper::astro {
enum class EventId { april2024, february2027, november2022, saturn2025, jupiterSaturn2020, count };
enum class PlanetObservation { none, saturn, conjunction };

struct EventView {
    double day, yaw, pitch;
};
struct EventTimeline {
    double start, peak, end;
};
struct LunarContacts {
    EventTimeline timeline;
    double umbraStart,totalStart,totalEnd,umbraEnd;
};
struct PlanetEvent {
    EventTimeline timeline;
    double separationRadians, distanceKm;
};
struct PlanetSky {
    solar::Vec saturn, jupiter, forward;
    double fieldOfViewDegrees;
};
std::optional<PlanetEvent> planetEvent(EventId);
std::optional<PlanetSky> planetSky(PlanetObservation,double tdbDay);
std::optional<LunarContacts> lunarContacts();
bool isLunarEventDay(double tdbDay);
solar::Sunlight lunarEclipseLight(double tdbDay,solar::Sunlight nominal);

bool isEclipseEventDay(double tdbDay);
// All paths use the local JPL table. An unavailable table yields no event.
std::optional<EventView> eventView(EventId);
std::optional<EventTimeline> eventTimeline(EventId);
std::span<const GeographicPoint> eclipseTrack(double tdbDay);
solar::Vec eclipseSurfaceDirection(GeographicPoint,double tdbDay);
std::optional<EclipseSite> eclipseEventSite(double tdbDay);
std::optional<EclipseIllumination> eclipseShadow(double tdbDay);
}
