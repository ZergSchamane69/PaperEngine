#include "store.hpp"
#include "engine/parameters.hpp"
#include <algorithm>

namespace paper::control {
namespace {
constexpr size_t configLimit = 8*1024*1024;
struct TemporaryFile {
    std::filesystem::path path;
    ~TemporaryFile() { DeleteFileW(path.c_str()); }
};
void emit(const std::filesystem::path& file,const json::JsonObject& value) {
    const auto bytes = utf8(value.Stringify());
    if (bytes.size()>configLimit) throw std::runtime_error("configuration exceeds file budget");
    const auto raw = CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    winCheck(raw!=INVALID_HANDLE_VALUE,"create temporary JSON");
    Handle handle(raw);
    DWORD written{};
    winCheck(WriteFile(raw,bytes.data(),DWORD(bytes.size()),&written,nullptr) && written==bytes.size(),"write JSON");
    winCheck(FlushFileBuffers(raw)!=FALSE,"flush JSON");
}
std::optional<SavedSelection> readSaved(const std::filesystem::path& path) try {
    if (!isPlainFile(path)) return {};
    const auto obj = readJson(path,configLimit);
    if (obj.GetNamedNumber(L"formatVersion")!=1) return {};
    SavedSelection data;
    data.revision = obj.GetNamedString(L"storeRevision");
    if (!isUuid(data.revision)) return {};
    data.wallpaper = obj.GetNamedString(L"wallpaperId",L"");
    data.name = obj.GetNamedString(L"name",L"");
    data.profile = obj.GetNamedString(L"profileId",L"");
    data.request = obj.GetNamedString(L"lastRequestId",L"");
    data.preset = obj.GetNamedString(L"presetId",L"");
    data.config = obj.GetNamedObject(L"config");
    return data;
} catch (...) { return {}; }
}
bool isUuid(std::wstring_view value) {
    if (value.size()!=36) return false;
    for (size_t i=0;i<value.size();++i) {
        if (i==8 || i==13 || i==18 || i==23) {
            if (value[i]!=L'-') return false;
        } else if (std::wstring_view(L"0123456789abcdefABCDEF").find(value[i])==std::wstring_view::npos) return false;
    }
    return true;
}
bool isPlainFile(const std::filesystem::path& path,bool directory) {
    const auto attributes = GetFileAttributesW(path.c_str());
    return attributes!=INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
        bool(attributes & FILE_ATTRIBUTE_DIRECTORY)==directory;
}
std::optional<SavedSelection> readActive(const std::filesystem::path& root) {
    if (auto active = readSaved(root/L"active.json")) return active;
    return readSaved(root/L"active.bak");
}
std::optional<SavedSelection> readBackup(const std::filesystem::path& root) {
    return readSaved(root/L"active.bak");
}
void writeJson(const std::filesystem::path& file,const json::JsonObject& value,bool replace) {
    std::filesystem::create_directories(file.parent_path());
    TemporaryFile temporary{file.parent_path()/(uuid()+L".tmp")};
    emit(temporary.path,value);
    winCheck(MoveFileExW(temporary.path.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH |
        (replace ? MOVEFILE_REPLACE_EXISTING : 0))!=FALSE,"publish JSON");
}
std::optional<astro::ObserverSite> readObserverSite(const std::filesystem::path& root) try {
    const auto file=root/L"observer-site.json";
    if (!isPlainFile(file)) return {};
    const auto value=readJson(file,1024);
    if (value.GetNamedNumber(L"format")!=1.) return {};
    const astro::ObserverSite site{value.GetNamedNumber(L"latitude"),value.GetNamedNumber(L"longitude")};
    return astro::validSite(site) ? std::optional(site) : std::nullopt;
} catch (...) { return {}; }
void saveObserverSite(const std::filesystem::path& root,std::optional<astro::ObserverSite> site) {
    const auto file=root/L"observer-site.json";
    if (!site) {
        std::filesystem::remove(file);
        return;
    }
    if (!astro::validSite(*site)) throw std::invalid_argument("invalid observer coordinates");
    json::JsonObject value;
    value.SetNamedValue(L"format",json::JsonValue::CreateNumberValue(1));
    value.SetNamedValue(L"latitude",json::JsonValue::CreateNumberValue(site->latitude));
    value.SetNamedValue(L"longitude",json::JsonValue::CreateNumberValue(site->longitude));
    writeJson(file,value);
}
void saveActive(const std::filesystem::path& root,const SavedSelection& data,std::wstring_view expected) {
    const auto file = root/L"active.json", backup = root/L"active.bak";
    std::filesystem::create_directories(root);
    json::JsonObject value;
    auto str = [&](auto key,std::wstring_view text) { value.SetNamedValue(key,json::JsonValue::CreateStringValue(text)); };
    value.SetNamedValue(L"formatVersion",json::JsonValue::CreateNumberValue(1));
    value.SetNamedValue(L"config",data.config);
    str(L"storeRevision",data.revision);
    str(L"wallpaperId",data.wallpaper);
    str(L"name",data.name);
    str(L"profileId",data.profile);
    str(L"lastRequestId",data.request);
    str(L"presetId",data.preset);
    TemporaryFile temporary{root/(uuid()+L".tmp")};
    emit(temporary.path,value);
    const auto raw = CreateFileW((root/L"active.lock").c_str(),GENERIC_READ | GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    winCheck(raw!=INVALID_HANDLE_VALUE,"lock active store");
    Handle lock(raw);
    const auto old = readActive(root);
    if ((old ? std::wstring_view(old->revision) : std::wstring_view{})!=expected)
        throw std::runtime_error("active storage revision changed");
    const BOOL published = readSaved(file) ?
        ReplaceFileW(file.c_str(),temporary.path.c_str(),backup.c_str(),0,nullptr,nullptr) :
        MoveFileExW(temporary.path.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH | MOVEFILE_REPLACE_EXISTING);
    const auto error = GetLastError();
    if (!published) {
        const auto current = readSaved(file);
        if (!current || current->revision!=data.revision)
            throw std::system_error(static_cast<int>(error),std::system_category(),"publish active configuration");
    }
}
json::JsonObject itemConfig(std::wstring_view wallpaper,const std::filesystem::path& library) {
    json::JsonObject config, animation;
    std::wstring_view type;
    std::filesystem::path asset;
    if (const auto* desc = generator(wallpaper); desc && desc->wallpaper==wallpaper) type = desc->id;
    else if (wallpaper==L"builtin.segel") { type = L"clip"; asset = executableDir()/L"segel.json"; }
    else {
        if (!isUuid(wallpaper)) throw std::invalid_argument("unknown wallpaper ID");
        const auto items = library/L"items";
        const auto folder = items/std::wstring(wallpaper);
        if (!isPlainFile(items.parent_path(),true) || !isPlainFile(items,true) || !isPlainFile(folder,true) ||
            !isPlainFile(folder/L"manifest.json") || !isPlainFile(folder/L"clip.json"))
            throw std::invalid_argument("missing or redirected wallpaper asset");
        const auto item = readJson(folder/L"manifest.json",maxFrame);
        const auto source = item.GetNamedObject(L"source");
        if (item.GetNamedNumber(L"manifestVersion")!=1 || item.GetNamedString(L"id")!=wallpaper ||
            item.GetNamedString(L"kind")!=L"clip" || source.GetNamedString(L"type")!=L"clip" ||
            source.GetNamedString(L"file")!=L"clip.json" || source.GetNamedNumber(L"schemaVersion")!=1)
            throw std::invalid_argument("invalid clip manifest");
        type = L"clip";
        asset = folder/L"clip.json";
        mergeSettings(config,item.GetNamedObject(L"parameters",json::JsonObject{}));
        animation = config.GetNamedObject(L"animation",json::JsonObject{});
    }
    animation.SetNamedValue(L"type",json::JsonValue::CreateStringValue(type));
    if (!asset.empty()) animation.SetNamedValue(L"file",json::JsonValue::CreateStringValue(asset.wstring()));
    config.SetNamedValue(L"animation",animation);
    config.SetNamedValue(L"schemaVersion",json::JsonValue::CreateNumberValue(1));
    versionAnimation(config);
    return config;
}
json::JsonObject profileCalibration(std::wstring_view id) {
    if (id==L"windows") return json::JsonObject{};
#ifndef PAPER_PORTABLE
    if (id==L"table-27g2g8")
        return readJson(executableDir()/L"calibration-27g2g8-wave.json",maxFrame).GetNamedObject(L"calibration");
#endif
    if (!isUuid(id)) throw std::invalid_argument("unknown calibration profile");
    const auto folder = storeRoot()/L"Library"/L"profiles";
    const auto path = folder/(std::wstring(id)+L".json");
    if (!isPlainFile(folder.parent_path(),true) || !isPlainFile(folder,true) || !isPlainFile(path))
        throw std::invalid_argument("missing calibration profile");
    const auto profile = readJson(path,maxFrame);
    if (profile.GetNamedNumber(L"profileVersion")!=1 || profile.GetNamedString(L"id")!=id)
        throw std::invalid_argument("invalid calibration profile");
    return profile.GetNamedObject(L"calibration");
}
std::vector<std::pair<std::wstring,std::wstring>> profiles() {
    std::vector<std::pair<std::wstring,std::wstring>> entries{
        {L"windows",L"Windows-Standard"}};
#ifndef PAPER_PORTABLE
    entries.emplace_back(L"table-27g2g8",L"Kalibriertes Tischprofil");
#endif
    const auto folder = storeRoot()/L"Library"/L"profiles";
    if (!isPlainFile(folder.parent_path(),true) || !isPlainFile(folder,true)) return entries;
    std::error_code error;
    for (std::filesystem::directory_iterator it(folder,error),end; !error && it!=end; it.increment(error)) {
        const auto& file = it->path();
        const auto id = file.stem().wstring();
        if (file.extension()!=L".json" || !isUuid(id) || !isPlainFile(file)) continue;
        try {
            const auto value = readJson(file,maxFrame);
            const auto name = value.GetNamedString(L"name");
            if (name.size()>128 || name.empty() || value.GetNamedNumber(L"profileVersion")!=1 ||
                value.GetNamedString(L"id")!=id) continue;
            entries.emplace_back(id,std::wstring(name));
        } catch (...) {}
    }
    return entries;
}
void mergeSettings(const json::JsonObject& target,const json::JsonObject& changes) {
    for (auto item : changes) {
        const auto key = item.Key();
        if (key==L"fps") { target.SetNamedValue(key,item.Value()); continue; }
        if (key!=L"animation" && key!=L"playback" && key!=L"palette")
            throw std::invalid_argument("invalid settings group");
        auto group = target.GetNamedObject(key,json::JsonObject{});
        for (auto field : changes.GetNamedObject(key)) {
            if (key==L"animation" && (field.Key()==L"type" || field.Key()==L"file" || field.Key()==L"generatorVersion"))
                throw std::invalid_argument("source is selected by wallpaper ID");
            group.SetNamedValue(field.Key(),field.Value());
        }
        target.SetNamedValue(key,group);
    }
}
void versionAnimation(const json::JsonObject& config) {
    const auto animation = config.GetNamedObject(L"animation",json::JsonObject{});
    const auto type = animation.GetNamedString(L"type",L"wave");
    const auto* desc = generator(std::wstring_view(type));
    if (!desc) return;
    if (config.HasKey(L"animation") && !animation.HasKey(L"type"))
        animation.SetNamedValue(L"type",json::JsonValue::CreateStringValue(type));
    bool extended = desc->type!=SourceType::wave && desc->type!=SourceType::torus;
    for (const auto& field : desc->fields) extended |= !field.legacy && animation.HasKey(field.id);
    if (extended) {
        animation.SetNamedValue(L"generatorVersion",json::JsonValue::CreateNumberValue(desc->version));
        config.SetNamedValue(L"animation",animation);
        config.SetNamedValue(L"schemaVersion",json::JsonValue::CreateNumberValue(2));
    } else {
        animation.Remove(L"generatorVersion");
        config.SetNamedValue(L"schemaVersion",json::JsonValue::CreateNumberValue(1));
    }
}
}
