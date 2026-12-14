#pragma once
#include "pipe.hpp"
#include "explorer/local_sky.hpp"

namespace paper::control {
struct SavedSelection {
    std::wstring revision, wallpaper, name, profile, request, preset;
    json::JsonObject config{nullptr};
};
std::optional<SavedSelection> readActive(const std::filesystem::path& root);
std::optional<SavedSelection> readBackup(const std::filesystem::path& root);
void saveActive(const std::filesystem::path& root,const SavedSelection&,std::wstring_view expected);
void writeJson(const std::filesystem::path& file,const json::JsonObject&,bool replace = true);
std::optional<astro::ObserverSite> readObserverSite(const std::filesystem::path& root);
void saveObserverSite(const std::filesystem::path& root,std::optional<astro::ObserverSite>);
bool isUuid(std::wstring_view);
bool isPlainFile(const std::filesystem::path&,bool directory = false);
json::JsonObject itemConfig(std::wstring_view wallpaper,const std::filesystem::path& library = storeRoot()/L"Library");
json::JsonObject profileCalibration(std::wstring_view id);
std::vector<std::pair<std::wstring,std::wstring>> profiles();
void mergeSettings(const json::JsonObject& target,const json::JsonObject& changes);
void versionAnimation(const json::JsonObject& config);
}
