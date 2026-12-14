#pragma once
#include "engine/animation.hpp"
#include "json_file.hpp"
#include <filesystem>
#include <optional>
#include <map>

namespace paper {
enum class Command : unsigned { run, pause, resume, stop, reload, stats, applyConfig };
struct Settings {
    int seconds = 0;
    unsigned interactionKey=0x20; // VK_SPACE
    bool preview = false, sample1080 = false, sprites = false, profile = false;
    Command command = Command::run;
    std::filesystem::path log, file;
    bool explicitConfig{};
    std::optional<int> overrideFps;
    std::wstring configJson;
};
using MonitorCalibration = std::map<std::wstring,Calibration>;
struct Selection {
    MonitorCalibration calibration;
    ValidatedSpec spec;
    Source source;
    Theme theme;
    int fps = 30;
    std::int64_t speed = 1000;
    size_t residentBytes{};
    bool sameSource{}, updateInPlace{}, preserveMediaTime{};
    std::wstring configJson;
};
Settings settings(int argc, wchar_t** argv);
Selection loadSelection(const Settings&, const ValidatedSpec* active = nullptr,
                        PreparedAsset activeClip = {}, size_t activeBytes = 0);
GeneratorParams readParameters(const GeneratorDesc&,const json::JsonObject&,bool legacy = false);
json::JsonObject writeParameters(const GeneratorDesc&,const GeneratorParams&);
}
