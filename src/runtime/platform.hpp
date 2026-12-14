#pragma once
#include "engine/core.hpp"
#include <windows.h>
#include <filesystem>
#include <string>
#include <system_error>

namespace paper {
inline void winCheck(bool ok, const char* where) {
    if (!ok) throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), where);
}
inline void hrCheck(HRESULT hr, const char* where) {
    if (FAILED(hr)) throw std::system_error(static_cast<int>(hr), std::system_category(), where);
}
struct Handle {
    HANDLE value{};
    ~Handle() { if (value) CloseHandle(value); }
    explicit Handle(HANDLE h) : value(h) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};
struct Monitor {
    HMONITOR handle{};
    Rect rect{}, work{};
    UINT dpi{};
    std::wstring source;
    struct Target {
        std::wstring path, name;
        UINT numerator, denominator, rotation;
        UINT preferredWidth{}, preferredHeight{};
    };
    std::vector<Target> targets;
};
std::vector<Monitor> displays();
std::string utf8(std::wstring_view value);
std::filesystem::path executableDir();

struct Host {
    HWND parent{}, icons{}, background{};
    bool raised{};
    DWORD explorer{};
    static Host discover();
    bool attached() const;
    bool valid(HWND view, Rect expected) const;
    void position(HWND view, Rect rect) const;
};
bool covered(const Monitor& monitor);
}
