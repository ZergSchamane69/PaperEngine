#pragma once
#include "control/store.hpp"

namespace paper::manager {
struct Item {
    std::wstring id, name, kind, description, preset;
    std::wstring changes;
    bool favorite{}, available = true;
};
inline std::filesystem::path libraryRoot() { return control::storeRoot()/L"Library"; }
std::vector<Item> library(const std::filesystem::path& root = libraryRoot());
std::wstring importClip(const std::filesystem::path&,const std::filesystem::path& root = libraryRoot());
std::wstring savePreset(const Item&,std::wstring_view name,const json::JsonObject& changes,
                        const std::filesystem::path& root = libraryRoot());
void setFavorite(std::wstring_view id,bool favorite,const std::filesystem::path& root = libraryRoot());
std::filesystem::path chooseClip(HWND);
}
