#include "platform.hpp"
#include <shellscalingapi.h>
#include <algorithm>
#include <exception>
#include <stdexcept>

namespace paper {
static Rect rect(RECT r) { return {r.left, r.top, r.right, r.bottom}; }
struct Enumeration { std::vector<Monitor> monitors; std::exception_ptr error; };
static BOOL CALLBACK collect(HMONITOR handle, HDC, LPRECT, LPARAM data) noexcept {
    auto& list = *reinterpret_cast<Enumeration*>(data);
    try {
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        winCheck(GetMonitorInfoW(handle, &info), "GetMonitorInfo");
        UINT x{}, y{};
        hrCheck(GetDpiForMonitor(handle, MDT_EFFECTIVE_DPI, &x, &y), "GetDpiForMonitor");
        list.monitors.push_back({handle, rect(info.rcMonitor), rect(info.rcWork), x, info.szDevice, {}});
        return TRUE;
    } catch (...) { list.error = std::current_exception(); return FALSE; }
}
std::vector<Monitor> displays() {
    constexpr UINT flags = QDC_ONLY_ACTIVE_PATHS | QDC_VIRTUAL_MODE_AWARE | QDC_VIRTUAL_REFRESH_RATE_AWARE;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    for (unsigned attempt = 0;; ++attempt) {
        if (attempt == 4) throw std::runtime_error("unstable display snapshot");
        UINT32 pc{}, mc{};
        LONG rc = GetDisplayConfigBufferSizes(flags, &pc, &mc);
        if (rc != ERROR_SUCCESS) throw std::system_error(rc, std::system_category(), "GetDisplayConfigBufferSizes");
        paths.resize(pc);
        modes.resize(mc);
        rc = QueryDisplayConfig(flags, &pc, paths.data(), &mc, modes.data(), nullptr);
        if (rc == ERROR_INSUFFICIENT_BUFFER) continue;
        if (rc != ERROR_SUCCESS) throw std::system_error(rc, std::system_category(), "QueryDisplayConfig");
        paths.resize(pc);
        break;
    }
    Enumeration list;
    BOOL ok = EnumDisplayMonitors(nullptr, nullptr, collect, reinterpret_cast<LPARAM>(&list));
    if (list.error) std::rethrow_exception(list.error);
    winCheck(ok, "EnumDisplayMonitors");
    for (const auto& p : paths) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
        source.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(source), p.sourceInfo.adapterId, p.sourceInfo.id};
        DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
        target.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof(target), p.targetInfo.adapterId, p.targetInfo.id};
        for (auto* header : {&source.header, &target.header}) {
            LONG rc = DisplayConfigGetDeviceInfo(header);
            if (rc != ERROR_SUCCESS) throw std::system_error(rc, std::system_category(), "DisplayConfigGetDeviceInfo");
        }
        auto it = std::find_if(list.monitors.begin(), list.monitors.end(), [&](const Monitor& m) {
            return _wcsicmp(source.viewGdiDeviceName, m.source.c_str()) == 0;
        });
        if (it == list.monitors.end()) throw std::runtime_error("display source changed during enumeration");
        auto hz = p.targetInfo.refreshRate;
        DISPLAYCONFIG_TARGET_PREFERRED_MODE preferred{};
        preferred.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_PREFERRED_MODE,sizeof(preferred),
                            p.targetInfo.adapterId,p.targetInfo.id};
        DisplayConfigGetDeviceInfo(&preferred.header);
        it->targets.push_back({target.monitorDevicePath, target.monitorFriendlyDeviceName,
                               hz.Numerator, hz.Denominator, static_cast<UINT>(p.targetInfo.rotation),
                               preferred.width, preferred.height});
    }
    if (list.monitors.empty() || std::any_of(list.monitors.begin(), list.monitors.end(),
        [](const Monitor& m) { return m.targets.empty(); })) throw std::runtime_error("incomplete display snapshot");
    return list.monitors;
}
}
