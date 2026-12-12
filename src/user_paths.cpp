#include "user_paths.hpp"
#include <windows.h>
#include <shlobj.h>
#include <memory>
#include <stdexcept>

namespace paper::control {
std::filesystem::path storeRoot() {
    wchar_t* path{};
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path)))
        throw std::runtime_error("local application data unavailable");
    const std::unique_ptr<void,decltype(&CoTaskMemFree)> memory(path,CoTaskMemFree);
#ifdef PAPER_PORTABLE
    return std::filesystem::path(path)/L"PaperEngine.Portable";
#else
    return std::filesystem::path(path)/L"PaperEngine";
#endif
}
}
