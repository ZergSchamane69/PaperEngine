#pragma once
#include "explorer/local_sky.hpp"
#include <chrono>
#include <winrt/Windows.Devices.Geolocation.h>

namespace paper::manager {
enum class LocationState { off, pending, denied, unavailable, current, coarse, stale };
using LocationAccess=winrt::Windows::Devices::Geolocation::GeolocationAccessStatus;
using LocationSource=winrt::Windows::Devices::Geolocation::PositionSource;
LocationState locationAccessState(LocationAccess);
std::wstring_view locationSourceName(LocationSource);
struct LocationFix {
    astro::ObserverSite site;
    double accuracyMetres;
    std::chrono::seconds age;
    LocationSource source;
    LocationState quality() const;
};
class WindowsLocation {
    using Position=winrt::Windows::Devices::Geolocation::Geoposition;
    winrt::Windows::Devices::Geolocation::Geolocator locator_{nullptr};
    winrt::Windows::Foundation::IAsyncOperation<LocationAccess> access_{nullptr};
    winrt::Windows::Foundation::IAsyncOperation<Position> position_{nullptr};
    LocationState state_=LocationState::off;
    std::optional<LocationFix> fix_;
    winrt::Windows::Foundation::DateTime stamp_{};
    std::chrono::steady_clock::time_point retry_{};
public:
    void start();
    void stop() noexcept;
    void poll() noexcept;
    bool enabled() const { return state_!=LocationState::off; }
    LocationState state() const { return state_; }
    const auto& fix() const { return fix_; }
    std::optional<astro::ObserverSite> usableSite() const;
};
}
