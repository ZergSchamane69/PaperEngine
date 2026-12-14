#pragma once
#include "rendering/earth_material.hpp"
#include "astronomical_time.hpp"
#include "astronomical_events.hpp"
#include "local_sky.hpp"
#include "ephemerides.hpp"
#include "solar_interaction.hpp"
#include "satellites.hpp"
#include "galaxy_field.hpp"
#include <algorithm>

namespace paper {
class SolarExplorer {
    struct View {
        std::array<double,solar::count> weights{};
        solar::Vec anchorPc{};
        solar::Vec systemKm{};
        double logKm{}, yaw{}, pitch{}, follow{};
        int target{};
    };
    struct Disc {
        int id{};
        Point center{};
        double depth{}, radius{}, bound{};
        universe::Vector localEye{};
        solar::Orientation orientation{};
        solar::Sunlight light{};
        double detail{}, markerLight=1.;
        bool visible{}, coveredCenter{};
        CellRect label{};
    };
    struct Segment { Point a,b; };
    GeneratorParams params_;
    SurfaceNoise noise_;
    AsciiRamp ramp_;
    PointFrame stars_;
    std::vector<universe::Vector> sky_;
    static constexpr int orbitSteps = 128;
    std::vector<solar::Vec> tracks_;
    std::vector<Segment> lines_;
    solar::SystemFrame frame_{};
    std::array<Point,orbitSteps> anomalies_{};
    View start_{}, target_{};
    double travelStart_{}, travelDuration_{}, cruiseLogKm_{};
    astro::SimulationClock clock_;
    universe::Camera camera_{};
    solar::Vec eye_{};
    galactic::Location origin_{};
    std::optional<galactic::GalaxyField> galaxyField_;
    std::optional<WorldBox> previewCoverage_;
    std::array<solar::SkyHit,galactic::count> skyHits_{};
    std::array<uint8_t,galactic::count> skyLabelSlots_{};
    std::array<Disc,galactic::count-galactic::proxima> systemDiscs_{};
    struct FieldStar { solar::Vec pc; double light; uint32_t color; };
    static constexpr int starsPerRegion=96;
    struct StarRegion {
        int x{},y{},z{}; bool ready{};
        std::array<FieldStar,starsPerRegion> stars{};
    };
    struct VisibleStar { int x,y; GlyphId glyph; uint32_t color; };
    std::vector<StarRegion> starRegions_;
    std::vector<VisibleStar> fieldStars_;
    void prepareNeighborhood(const View&);
    void prepareSystems(const View&);
    SurfaceSample systemSurface(const Disc&,const universe::Hit&,universe::Vector ray) const;
    const Disc* systemDisc(int id) const;
    double distance_{}, day_{}, annotationScale_=1, galaxyExposure_{};
    int shownTarget_{};
    EarthLighting earth_{};
    std::optional<astro::EclipseIllumination> eclipse_;
    std::optional<astro::ObserverSite> site_;
    std::optional<Point> siteMarker_;
    std::optional<astro::LocalSky> horizon_;
    std::optional<double> horizonDay_;
    astro::HorizonAxes horizonAxes_{};
    astro::Horizontal centerHorizontal_{};
    std::optional<Point> localGalacticCenter_;
    std::array<std::optional<Point>,solar::count> localObjects_{};
    Point horizonCenter_{};
    double horizonRadius_{};
    void sampleHorizon();
    bool lunarTint_{};
    std::vector<Point> eclipseTrack_;
    std::array<Disc,solar::count> discs_{};
    std::array<int,solar::count> farFirst_{};
    solar::Vec startOffset_{}, shownOffset_{};
    sat::Catalog catalog_;
    std::optional<sat::Axes> satelliteAxes_;
    std::optional<sat::Temestate> tracked_;
    struct OrbitPoint { int norad; sat::Family family; solar::Vec position; };
    std::vector<OrbitPoint> satellites_;
    std::array<std::shared_ptr<std::vector<solar::SatelliteMarker>>,2> markerPool_;
    std::shared_ptr<std::vector<solar::SatelliteMarker>> markers_;
    std::vector<Segment> satelliteLines_;
    std::vector<solar::Vec> trail_;
    int trailId_{};
    double trailDay_{};
    void loadSatellites(const GeneratorParams&);
    void sampleSatellites(double distance);
    void projectSatellites();
    View viewAt(double seconds) const;
    double dayAt(double seconds) const;
    std::optional<Point> project(solar::Vec position,double& depth) const;
    std::optional<Point> project(galactic::Location position,double& depth) const;
    void prepareTracks();
    void prepareLabels();
    void prepareSkyLabels();
    std::string_view skyLabel(int id) const;
    uint32_t skyLabelInk(int id) const;
    SurfaceSample surface(const Disc&,Point) const;
public:
    WorldBox world = previewWorld;
    explicit SolarExplorer(const GeneratorParams&);
    static size_t storage();
    void update(const GeneratorParams&,MediaTime);
    void steer(const solar::Navigation&,MediaTime);
    void sample(MediaTime);
    bool profilePhases{};
    double stateMs{},galacticMs{};
    size_t cachedRegions() const { return starRegions_.size(); }
    size_t visibleFieldStars() const { return fieldStars_.size(); }
    bool animated(MediaTime) const;
    Tile tile(const Grid&,Scratch&) const;
    solar::PickingFrame picking() const;
    int pick(Point worldPoint) const { return picking().pick(worldPoint); }
    const sat::Catalog& satelliteCatalog() const { return catalog_; }
    const auto& trackedState() const { return tracked_; }
    const auto& satelliteAxes() const { return satelliteAxes_; }
    const auto& horizon() const { return horizon_; }
    const auto& galacticCenterHorizontal() const { return centerHorizontal_; }
    void observerSite(std::optional<astro::ObserverSite> site);
    std::optional<astro::ObserverSite> earthSurfaceAt(Point) const;
    bool atSiteMarker(Point) const;
    std::string objectName(int pickId) const;
    double overviewZoom() const;
    double viewLogKm() const { return std::log10(distance_); }
    double kmPerWorldUnit() const { return camera_.focalLength ? distance_/camera_.focalLength : 0.; }
    void previewCoverage(WorldBox box) { previewCoverage_=box; }
    const galactic::GalaxyField* galaxyField() const {return galaxyField_ ? &*galaxyField_ : nullptr;}
    void annotationScale(double scale) { annotationScale_=std::max(1.,scale); }
    size_t captions(const Projection&,std::span<GlyphCaption>) const;
    void settle() { travelDuration_ = 0; }
    double simulationDay() const { return day_; }
    const solar::SystemFrame& systemFrame() const { return frame_; }
    double currentDay(MediaTime t) const;
};
}
