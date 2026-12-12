#include "location.hpp"
#include <utility>
#include <winrt/Windows.Foundation.h>

using namespace std::chrono_literals;
namespace paper::manager {
namespace geo=winrt::Windows::Devices::Geolocation;
using winrt::Windows::Foundation::AsyncStatus;

LocationState LocationFix::quality() const {
    if (source==LocationSource::IPAddress || !astro::validSite(site) ||
        !std::isfinite(accuracyMetres) || accuracyMetres<0. || age< -5s)
        return LocationState::unavailable;
    if (age>120s) return LocationState::stale;
    return accuracyMetres>5000. ? LocationState::coarse : LocationState::current;
}
LocationState locationAccessState(LocationAccess access) {
    if (access==LocationAccess::Allowed) return LocationState::pending;
    return access==LocationAccess::Denied ? LocationState::denied : LocationState::unavailable;
}
std::wstring_view locationSourceName(LocationSource source) {
    switch (source) {
    case LocationSource::Satellite: return L"Satellit";
    case LocationSource::WiFi: return L"WLAN";
    case LocationSource::Cellular: return L"Mobilfunk";
    case LocationSource::Default: return L"Standardposition";
    default: return L"Quelle nicht angegeben";
    }
}
void WindowsLocation::start() {
    stop();
    state_=LocationState::pending;
    try { access_=geo::Geolocator::RequestAccessAsync(); }
    catch (...) { state_=LocationState::unavailable; }
}
void WindowsLocation::stop() noexcept {
    try { if (access_) access_.Cancel(); } catch (...) {}
    try { if (position_) position_.Cancel(); } catch (...) {}
    access_=nullptr;
    position_=nullptr;
    locator_=nullptr;
    fix_.reset();
    state_=LocationState::off;
}
std::optional<astro::ObserverSite> WindowsLocation::usableSite() const {
    return fix_ && (state_==LocationState::current || state_==LocationState::coarse) ?
        std::optional(fix_->site) : std::nullopt;
}
void WindowsLocation::poll() noexcept try {
    if (access_ && access_.Status()!=AsyncStatus::Started) {
        const auto request=std::exchange(access_,nullptr);
        state_=locationAccessState(request.GetResults());
        if (state_!=LocationState::pending) return;
        locator_=geo::Geolocator{};
        retry_={};
    }
    if (!locator_) return;
    using Status=geo::PositionStatus;
    const auto status=locator_.LocationStatus();
    if (status==Status::Disabled || status==Status::NotAvailable) {
        if (position_) position_.Cancel();
        position_=nullptr;
        fix_.reset();
        state_=status==Status::Disabled ? LocationState::denied : LocationState::unavailable;
        return;
    }
    if (position_ && position_.Status()!=AsyncStatus::Started) {
        const auto request=std::exchange(position_,nullptr);
        const auto coordinate=request.GetResults().Coordinate();
        const auto position=coordinate.Point().Position();
        stamp_=coordinate.Timestamp();
        const auto source=coordinate.PositionSource();
        if (source==LocationSource::IPAddress) {
            fix_.reset();
            state_=LocationState::unavailable;
        } else fix_=LocationFix{{position.Latitude,position.Longitude},coordinate.Accuracy(),0s,source};
    }
    if (fix_) {
        fix_->age=std::chrono::duration_cast<std::chrono::seconds>(winrt::clock::now()-stamp_);
        state_=fix_->quality();
    }
    const auto now=std::chrono::steady_clock::now();
    if (!position_ && now>=retry_) {
        retry_=now+15s;
        position_=locator_.GetGeopositionAsync(30s,8s);
    }
} catch (const winrt::hresult_access_denied&) {
    fix_.reset();
    state_=LocationState::denied;
} catch (...) {
    fix_.reset();
    state_=LocationState::unavailable;
}
}
