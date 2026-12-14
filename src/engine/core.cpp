#include "core.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace paper {
Rect bounds(std::span<const Rect> monitors) {
    if (monitors.empty()) throw std::invalid_argument("empty topology");
    Rect result = monitors.front();
    for (const auto& r : monitors) {
        if (r.left >= r.right || r.top >= r.bottom) throw std::invalid_argument("empty viewport");
        result = {std::min(result.left, r.left), std::min(result.top, r.top),
                  std::max(result.right, r.right), std::max(result.bottom, r.bottom)};
    }
    return result;
}
void WorldBox::include(WorldBox other) {
    first = {std::min(first.x,other.first.x),std::min(first.y,other.first.y)};
    last = {std::max(last.x,other.last.x),std::max(last.y,other.last.y)};
}
Point Projection::toWorld(Point native) const {
    return {desktop.left + calibration.offsetX + native.x/calibration.scale,
            desktop.top + calibration.offsetY + native.y/calibration.verticalScale()};
}
Point Projection::toNative(Point world) const {
    return {(world.x - (desktop.left + calibration.offsetX))*calibration.scale,
            (world.y - (desktop.top + calibration.offsetY))*calibration.verticalScale()};
}
WorldBox Projection::sceneBounds() const {
    return {toWorld({0,0}),toWorld({double(desktop.width()),double(desktop.height())})};
}
Rect Projection::enclosingPixels() const {
    const auto [a,b] = sceneBounds();
    return {int(std::floor(a.x)),int(std::floor(a.y)),int(std::ceil(b.x)),int(std::ceil(b.y))};
}
static int floorCell(int pixel, int size) {
    return pixel / size - (pixel % size < 0);
}
Grid::Grid(Rect r) {
    if (r.left >= r.right || r.top >= r.bottom) throw std::invalid_argument("empty viewport");
    firstX = floorCell(r.left, cellWidth);
    firstY = floorCell(r.top, cellHeight);
    cols = floorCell(r.right - 1, cellWidth) - firstX + 1;
    rows = floorCell(r.bottom - 1, cellHeight) - firstY + 1;
    offsetX = -((r.left % cellWidth + cellWidth) % cellWidth);
    offsetY = -((r.top % cellHeight + cellHeight) % cellHeight);
}
CellRect cellBounds(const Grid& g) {
    return {g.firstX,g.firstY,g.firstX+g.cols,g.firstY+g.rows};
}
std::size_t cellCount(int cols, int rows) {
    if (cols <= 0 || rows <= 0 || size_t(cols) > SIZE_MAX / size_t(rows))
        throw std::invalid_argument("invalid cell dimensions");
    return size_t(cols) * size_t(rows);
}
Tile crop(Tile image, const Grid& grid) {
    auto g = cellBounds(grid);
    CellRect r{std::max(g.left,image.world.left),std::max(g.top,image.world.top),
               std::min(g.right,image.world.right),std::min(g.bottom,image.world.bottom)};
    if (r.left >= r.right || r.top >= r.bottom) return {};
    const auto x = size_t(int64_t(r.left)-image.world.left);
    const auto y = size_t(int64_t(r.top)-image.world.top);
    const auto w = size_t(int64_t(r.right)-r.left);
    const auto h = size_t(int64_t(r.bottom)-r.top);
    if (!image.stride || x > image.stride || w > image.stride-x ||
        y > SIZE_MAX-(h-1) || y+h-1 > image.storage.size()/image.stride)
        throw std::invalid_argument("invalid raster stride");
    const size_t last = (y+h-1)*image.stride;
    if (x+w > image.storage.size()-last) throw std::invalid_argument("truncated raster");
    const auto start = y*image.stride+x, count = (h-1)*image.stride+w;
    auto ink = image.ink;
    if (!ink.empty()) {
        if (start>ink.size() || count>ink.size()-start) throw std::invalid_argument("truncated ink raster");
        ink = ink.subspan(start,count);
    }
    return {r,image.storage.subspan(start,count),image.stride,ink};
}
Frame::Frame(Rect view) : grid(view), cells(cellCount(grid.cols,grid.rows)) {}
void Frame::wave(double seconds) {
    constexpr std::array<GlyphId,10> shades{0,1,2,3,4,5,6,7,8,9};
    fillWave(grid,cells,seconds,shades);
}
void fillWave(const Grid& grid, std::span<GlyphId> cells, double seconds, std::span<const GlyphId,10> ramp) {
    std::fill(cells.begin(), cells.end(), uint8_t{});
    // Sample global columns. Only the narrow wave bands generate non-space glyphs.
    constexpr int repeat = 23;
    for (int x = 0; x < grid.cols; ++x) {
        double phase = (grid.firstX + x) * 0.038 - seconds * 1.65;
        double crest = 5.7 * std::sin(phase) + 2.6 * std::sin(phase * 1.73 + seconds * 0.35);
        int middle = static_cast<int>(std::floor(crest));
        int row = (middle - grid.firstY) % repeat;
        if (row < 0) row += repeat;
        for (int y = row - repeat; y < grid.rows + 4; y += repeat) {
            for (int d = -3; d <= 4; ++d) {
                int localY = y + d;
                if (localY < 0 || localY >= grid.rows) continue;
                double distance = std::abs(d - (crest - middle));
                int shade = std::max(0, 9 - static_cast<int>(distance * 2.5));
                cells[size_t(localY) * grid.cols + x] = ramp[shade];
            }
        }
    }
}
Scheduler::Scheduler(int fps, Time now) : origin_(now), deadline_(now) {
    setRate(fps,now);
}
void Scheduler::setRate(int fps, Time now) {
    if (fps < 1 || fps > maxFps) throw std::invalid_argument("invalid cadence");
    fps_ = fps;
    gridOrigin_ = deadline_ = now;
}
Clock::duration Scheduler::activeTime(Time now) const {
    return (paused_ ? stoppedAt_ : now)-origin_;
}
Time Scheduler::atActiveTime(Clock::duration active) const {
    return active > Time::max()-origin_ ? Time::max() : origin_+active;
}
Time Scheduler::gridAtOrAfter(Time time) const {
    if (time <= gridOrigin_) return gridOrigin_;
    constexpr auto second = Clock::duration(std::chrono::seconds(1)).count();
    const auto phase = (time-gridOrigin_).count()%second;
    const auto index = (phase*fps_ + second-1)/second;
    const Clock::duration delay{index*second/fps_ - phase};
    return time + std::min(delay,Time::max()-time);
}
Time Scheduler::clipDeadline(Time boundary) const {
    if (boundary <= deadline_) return deadline_;
    // Integer-ms assets may place a change just beyond its nominal slot.
    const auto allowance = std::min(Clock::duration(std::chrono::milliseconds(1)),
                                    Clock::duration(std::chrono::seconds(1))/(2*fps_));
    if (boundary-deadline_ <= allowance) return boundary;
    return std::max(boundary,gridAtOrAfter(boundary-allowance));
}
double Scheduler::seconds(Time now) const {
    return std::chrono::duration<double>(activeTime(now)).count();
}
bool Scheduler::consume(Time now) {
    if (paused_ || now < deadline_) return false;
    deadline_ = now == Time::max() ? now : gridAtOrAfter(now+Clock::duration{1});
    return true;
}
void Scheduler::pause(bool stop, Time now) {
    if (stop == paused_) return;
    if (stop) stoppedAt_ = now;
    else {
        origin_ += now - stoppedAt_;
        gridOrigin_ = deadline_ = now;
    }
    paused_ = stop;
}
}
