#pragma once
#include <chrono>
#include <cstdint>
#include <span>
#include <optional>
#include <string_view>
#include <vector>

namespace paper {
struct Rect {
    int left, top, right, bottom;
    int width() const { return right - left; }
    int height() const { return bottom - top; }
    bool operator==(const Rect&) const = default;
};
Rect bounds(std::span<const Rect> monitors);
inline constexpr int cellWidth = 12, cellHeight = 20;
inline constexpr std::string_view palette = " .:-=+*#%@";
struct Point { double x, y; };
struct Calibration {
    double scale = 1, offsetX = 0, offsetY = 0;
    std::optional<double> scaleY{};
    bool referenceRaster = false;
    double verticalScale() const { return scaleY.value_or(scale); }
    bool operator==(const Calibration&) const = default;
};
// Exact scene extents. Map coordinates start at the top-left of the combined extents.
struct WorldBox {
    Point first, last;
    void include(WorldBox other);
    Point mapPoint(Point scene) const { return {scene.x-first.x,scene.y-first.y}; }
};
// Native coordinates here are relative to the monitor's illuminated top-left pixel edge.
struct Projection {
    Rect desktop;
    Calibration calibration;
    Point toWorld(Point native) const;
    Point toNative(Point world) const;
    WorldBox sceneBounds() const;
    Rect enclosingPixels() const;
};
struct Grid {
    int firstX, firstY, cols, rows, offsetX, offsetY;
    explicit Grid(Rect view);
};
using MediaTime = std::chrono::microseconds;
using GlyphId = std::uint8_t;
using CellRect = Rect;
inline constexpr int glyphCount = 95;
constexpr GlyphId glyphId(char ascii) { return static_cast<GlyphId>(ascii - ' '); }
struct Tile {
    CellRect world{};
    std::span<const GlyphId> storage;
    std::size_t stride{};
    std::span<const std::uint32_t> ink; // Empty or zero uses the theme foreground.
    bool groupColors = false; // Dense multicolour cells with non-overlapping glyphs.
};
struct Scratch {
    std::vector<GlyphId> cells;
    std::vector<std::uint32_t> ink;
};
struct GlyphCaption {
    std::string_view ascii;
    Point baseline;
    float scale;
    std::uint32_t ink;
};
struct Theme {
    std::uint32_t foreground = 0x6CE8BD, background = 0x09131B;
    bool operator==(const Theme&) const = default;
};
CellRect cellBounds(const Grid& grid);
std::size_t cellCount(int cols, int rows);
Tile crop(Tile image, const Grid& grid);
void fillWave(const Grid&, std::span<GlyphId>, double, std::span<const GlyphId, 10> ramp);

struct Frame {
    Grid grid;
    std::vector<uint8_t> cells;
    explicit Frame(Rect view);
    void wave(double seconds);
};
using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
inline constexpr int maxFps = 1000;
class Scheduler {
    int fps_{};
    Time origin_, gridOrigin_, deadline_, stoppedAt_;
    Time gridAtOrAfter(Time time) const;
    bool paused_ = false;
public:
    Scheduler(int fps, Time now);
    bool paused() const { return paused_; }
    Time deadline() const { return deadline_; }
    Clock::duration activeTime(Time now) const;
    Time atActiveTime(Clock::duration active) const;
    Time clipDeadline(Time boundary) const;
    void setRate(int fps, Time now);
    double seconds(Time now) const;
    bool consume(Time now);
    void pause(bool stop, Time now);
};
}
