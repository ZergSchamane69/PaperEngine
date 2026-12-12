#pragma once
#include "core.hpp"
#include <memory>
#include <filesystem>

namespace paper {
struct ClipData {
    int width{}, height{};
    std::vector<GlyphId> cells;
    std::vector<MediaTime> ends;
    size_t memoryBytes() const;
    bool operator==(const ClipData&) const = default;
};
using PreparedAsset = std::shared_ptr<const ClipData>;
PreparedAsset loadClip(const std::filesystem::path&, size_t inputBudget, size_t residentBudget);
CellRect placement(int x, int y, int width, int height);
}
