#pragma once
#include "runtime/config.hpp"
#include "rendering/render.hpp"

namespace paper::manager {
inline constexpr UINT previewVisibility = WM_APP + 1;

inline constexpr UINT explorerWheel = WM_APP+20, explorerDrag = WM_APP+21, explorerPick = WM_APP+22,
    explorerContext = WM_APP+23;
class Preview {
public:
    explicit Preview(HWND parent);
    ~Preview();
    void place(RECT area, bool visible);
    void select(Selection selection);
    void pause(bool paused);
    int pick(POINTS client) const;
    Point worldPoint(POINTS client) const;
    void observerSite(std::optional<astro::ObserverSite>);
    void speed(int64_t permille);
    void world(std::optional<WorldBox> total,std::optional<WorldBox> first);
    void suspend(bool suspended) { suspended_ = suspended; }
    const ValidatedSpec& spec() const { return spec_; }
    const Source& source() const { return source_; }
    size_t residentBytes() const { return residentBytes_; }
    void update(bool recalculateCoverage = false);
    bool visible() const { return visible_; }
    bool hasFrame() const { return drawn_.has_value(); }
    HWND window() const { return window_; }
    HANDLE frameTimer() const { return timer_.value; }
    bool paused() const { return paused_; }
    double solarDay() const {
        const auto active=std::chrono::duration_cast<MediaTime>(scheduler_.activeTime(Clock::now()));
        return std::get<SolarExplorer>(source_).currentDay(playback_.mediaAt(active));
    }
private:
    HWND parent_, window_{};
    Handle timer_{CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS)};
    RECT area_{};
    Projection projection_{};
    double rulerLength_{};
    bool rulerInAu_{};
    solar::PointerDrag drag_;
    std::optional<solar::PickingFrame> picking_;
    std::optional<astro::ObserverSite> site_;
    static LRESULT CALLBACK input(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
    bool shown_{}, paused_{}, suspended_{}, redraw_ = true, failed_{};
    bool coverageDirty_ = true, obscured_{}, visible_{};
    size_t residentBytes_{};
    std::unique_ptr<Graphics> graphics_;
    std::unique_ptr<Output> output_;
    Source source_{Wave{}};
    ValidatedSpec spec_;
    Theme theme_;
    Scheduler scheduler_{30,Clock::now()};
    PlaybackTime playback_;
    Grid grid_{{0,0,960,540}};
    WorldBox world_ = previewWorld, viewport_ = previewWorld;
    Scratch scratch_;
    SampleInfo sample_{};
    std::optional<uint64_t> drawn_;
    bool covered() const;
    std::optional<Time> due() const;
    void resetWindow();
};
}
