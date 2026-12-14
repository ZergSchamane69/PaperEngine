#include "animation.hpp"
#include <algorithm>
#include <climits>
#include <stdexcept>

namespace paper {
CellRect placement(int x, int y, int w, int h) {
    cellCount(w,h);
    if (x > INT_MAX-w || y > INT_MAX-h) throw std::invalid_argument("cell placement overflows");
    return {x,y,x+w,y+h};
}
size_t ClipData::memoryBytes() const {
    return cells.capacity()+ends.capacity()*sizeof(MediaTime);
}
SampleInfo Clip::prepare(MediaTime t) {
    const auto total = asset->ends.back();
    if (asset->ends.size()==1 || (!loop && t>=total)) {
        frame = asset->ends.size()-1;
        return {frame,Hold{}};
    }
    const auto within = loop ? t%total : t;
    const auto it = std::upper_bound(asset->ends.begin(),asset->ends.end(),within);
    frame = size_t(it-asset->ends.begin());
    if (!loop && frame+1==asset->ends.size()) return {frame,Hold{}};
    const auto until = *it-within;
    if (until > MediaTime::max()-t) return {frame,Hold{}};
    return {frame,At{t+until}};
}
Tile Clip::readTile(const Grid& grid) const {
    const auto area = size_t(asset->width)*asset->height;
    return crop({world,std::span(asset->cells).subspan(frame*area,area),size_t(asset->width)},grid);
}
}
