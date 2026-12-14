#include "engine/clip.hpp"
#include "json_file.hpp"
#include <climits>

namespace paper {
PreparedAsset loadClip(const std::filesystem::path& path, size_t inputBudget, size_t residentBudget) {
    const auto obj = readJson(path,inputBudget);
    if (obj.GetNamedNumber(L"schemaVersion")!=1) throw std::invalid_argument("unsupported clip schemaVersion");
    const auto width = int(exactInt(obj.GetNamedNumber(L"width"),1,INT_MAX));
    const auto height = int(exactInt(obj.GetNamedNumber(L"height"),1,INT_MAX));
    const auto area = cellCount(width,height);
    const auto frames = obj.GetNamedArray(L"frames");
    if (!frames.Size()) throw std::invalid_argument("clip is empty");
    if (area > SIZE_MAX-sizeof(MediaTime) || frames.Size() > residentBudget/(area+sizeof(MediaTime)))
        throw std::invalid_argument("clip exceeds resident budget");
    if (obj.HasKey(L"metadata")) {
        for (const auto& entry : obj.GetNamedObject(L"metadata")) {
            if (entry.Value().ValueType()!=json::JsonValueType::String)
                throw std::invalid_argument("clip metadata values must be strings");
        }
    }
    MediaTime elapsed{};
    auto duration = [](const json::JsonObject& frame) {
        constexpr auto maxMs = (int64_t{1} << 53)-1;
        return std::chrono::milliseconds(exactInt(frame.GetNamedNumber(L"durationMs"),1,maxMs));
    };
    for (uint32_t i=0; i<frames.Size(); ++i) {
        const auto frame = frames.GetObjectAt(i);
        const auto ms = duration(frame);
        if (ms > std::chrono::duration_cast<std::chrono::milliseconds>(MediaTime::max()-elapsed))
            throw std::invalid_argument("combined clip duration overflows");
        elapsed += ms;
        const auto rows = frame.GetNamedArray(L"rows");
        if (rows.Size()!=uint32_t(height))
            throw std::invalid_argument("wrong clip row count in frame "+std::to_string(i+1));
        for (uint32_t y=0; y<rows.Size(); ++y) {
            const auto row = rows.GetStringAt(y);
            if (row.size()!=uint32_t(width))
                throw std::invalid_argument("wrong clip width in frame "+std::to_string(i+1)+", row "+std::to_string(y+1));
            for (uint32_t x=0; x<row.size(); ++x)
                if (row[x]<L' ' || row[x]>L'~')
                    throw std::invalid_argument("expected printable ASCII in frame "+std::to_string(i+1)+
                                                ", row "+std::to_string(y+1)+", column "+std::to_string(x+1));
        }
    }
    auto clip = std::make_shared<ClipData>();
    clip->width = width;
    clip->height = height;
    clip->cells.reserve(area*frames.Size());
    clip->ends.reserve(frames.Size());
    elapsed = {};
    for (const auto& entry : frames) {
        const auto frame = entry.GetObject();
        elapsed += duration(frame);
        clip->ends.push_back(elapsed);
        for (const auto& entryRow : frame.GetNamedArray(L"rows")) {
            const auto row = entryRow.GetString();
            for (wchar_t ch : row) clip->cells.push_back(glyphId(static_cast<char>(ch)));
        }
    }
    return clip;
}
}
