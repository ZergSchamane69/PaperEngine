#pragma once
#include "runtime/platform.hpp"

namespace paper::manager {
std::filesystem::path thumbnailFile(std::wstring_view id,std::wstring_view style,UINT dpi);
HBITMAP captureThumbnail(HWND,int width,int height);
HBITMAP readThumbnail(const std::filesystem::path&,int width,int height);
void saveThumbnail(const std::filesystem::path&,HBITMAP);
}
