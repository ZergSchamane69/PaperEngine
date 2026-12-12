#include "animation.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>

namespace paper {
void Geometry::setLayout(std::vector<CellRect> areas) {
    if (areas.empty()) return;
    canvas = bounds(areas);
    int top = canvas.top, bottom = canvas.bottom;
    for (const auto r : areas) {
        top = std::max(top,r.top);
        bottom = std::min(bottom,r.bottom);
    }
    if (mode==GeometryMode::diagnosticMap) {
        // Use the shared vertical strip where possible so both seams stay visible.
        if (bottom-top<2) {
            top = canvas.top;
            bottom = canvas.bottom;
        }
        const int margin = (bottom-top)/8;
        diagonalTop = top+margin;
        diagonalBottom = bottom-1-margin;
        return;
    }
    // Run the marker along the shared strip when the monitors have one.
    sharedRow = top < bottom;
    if (sharedRow) markerY = top + (bottom-top)/2;
    else std::ranges::sort(areas, [](Rect a, Rect b) {
        return a.left != b.left ? a.left < b.left : a.top < b.top;
    });
    viewports = std::move(areas);
    sample(time);
}
void Geometry::sample(MediaTime now) {
    time = now;
    // One pass in twelve seconds, independent of refresh rate and number of outputs.
    constexpr int64_t period = 12000000;
    const auto phase = now.count() % period;
    if (sharedRow) {
        markerX = canvas.left + int(phase*canvas.width()/period);
        return;
    }
    // A stacked or staggered layout may have no common row. Visit every viewport centre.
    const int64_t position = phase * int64_t(viewports.size());
    const auto index = size_t(position/period);
    const Rect a = viewports[index], b = viewports[(index+1)%viewports.size()];
    const double t = double(position%period)/period;
    markerX = int(std::lerp(a.left+a.width()/2.0,b.left+b.width()/2.0,t));
    markerY = int(std::lerp(a.top+a.height()/2.0,b.top+b.height()/2.0,t));
}
static int positiveMod(int value, int period) {
    const int rem = value % period;
    return rem < 0 ? rem + period : rem;
}
static void drawDiagnosticMap(const Geometry& geometry, CellRect tile, const auto& put) {
    for (int y = tile.top; y < tile.bottom; ++y) {
        const bool horizontal = y%8==0;
        for (int x = tile.left; x < tile.right; ++x) {
            const bool vertical = x%12==0;
            if (horizontal && vertical) put(x,y,'+');
            else if (horizontal || vertical) put(x,y,'.');
        }
    }
    const auto& world = geometry.canvas;
    const int top = geometry.diagonalTop, bottom = geometry.diagonalBottom;
    const int run = world.width()-1, rise = bottom-top;
    auto rounded = [](int step,int length,int steps) {
        return int((int64_t(step)*length + steps/2)/steps);
    };
    // Travel along the longer axis so successive cells always touch.
    if (run>=rise) {
        for (int x = std::max(tile.left,world.left); x < std::min(tile.right,world.right); ++x) {
            const int offset = run ? rounded(x-world.left,rise,run) : 0;
            put(x,top+offset,'#');
            put(x,bottom-offset,'#');
        }
    } else {
        for (int y = std::max(tile.top,top); y < std::min(tile.bottom,bottom+1); ++y) {
            const int offset = rounded(y-top,run,rise);
            put(world.left+offset,y,'#');
            put(world.right-1-offset,y,'#');
        }
    }
}
Tile Geometry::tile(const Grid& grid, Scratch& scratch) const {
    const Rect r = cellBounds(grid);
    auto& cells = scratch.cells;
    cells.assign(cellCount(grid.cols,grid.rows),0);
    auto put = [&](int x,int y,char ch) {
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom)
            cells[size_t(y-r.top)*grid.cols+(x-r.left)] = glyphId(ch);
    };
    if (mode==GeometryMode::diagnosticMap) {
        drawDiagnosticMap(*this,r,put);
        return {r,cells,size_t(grid.cols)};
    }
    for (int y = r.top; y < r.bottom; ++y) {
        auto row = cells.begin() + size_t(y-r.top)*grid.cols;
        const bool horizontal = y%5 == 0;
        if (horizontal) std::fill_n(row,grid.cols,glyphId('-'));
        for (int x = r.left + positiveMod(-r.left,10); x < r.right; x += 10)
            row[x-r.left] = glyphId(horizontal ? '+' : '|');
    }
    // Label intersections with absolute cell coordinates. Include labels cut by a tile edge.
    for (int y = r.top + positiveMod(1-r.top,20); y < r.bottom; y += 20) {
        for (int x = r.left - positiveMod(r.left,50); x < r.right; x += 50) {
            char label[32];
            char* end = std::to_chars(label,label+sizeof label,x).ptr;
            *end++ = ',';
            end = std::to_chars(end,label+sizeof label,y-1).ptr;
            for (char* p = label; p < end; ++p) put(x+1+int(p-label),y,*p);
        }
    }
    for (const auto box : viewports) {
        for (int x = std::max(r.left,box.left); x < std::min(r.right,box.right); ++x) {
            put(x,box.top,'#');
            put(x,box.bottom-1,'#');
        }
        for (int y = std::max(r.top,box.top); y < std::min(r.bottom,box.bottom); ++y) {
            put(box.left,y,'#');
            put(box.right-1,y,'#');
        }
    }
    // A moving diagonal wraps vertically and goes through the centre of the marker.
    for (int x = r.left; x < r.right; ++x) {
        const int delta = int(std::floor(double(x-markerX)*canvas.height()/canvas.width()));
        put(x,canvas.top + positiveMod(markerY-canvas.top+delta,canvas.height()),'\\');
    }
    for (int dy=-2; dy<=2; ++dy)
        for (int dx=-3+std::abs(dy); dx<=3-std::abs(dy); ++dx) put(markerX+dx,markerY+dy,'@');
    return {r,cells,size_t(grid.cols)};
}
}
