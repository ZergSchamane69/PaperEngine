#include "platform.hpp"

namespace paper {
std::string utf8(std::wstring_view s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    winCheck(n > 0, "UTF-8 size");
    std::string out(n, '\0');
    winCheck(WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr) == n, "UTF-8");
    return out;
}
std::filesystem::path executableDir() {
    std::wstring path(512, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        winCheck(n != 0, "executable path");
        if (n < path.size()) return std::filesystem::path(path.substr(0, n)).parent_path();
        path.resize(path.size() * 2);
    }
}
}
