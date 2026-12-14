#pragma once
#include "platform.hpp"
#include "explorer/solar_interaction.hpp"
#include <functional>

namespace paper {
inline constexpr UINT desktopHotkeyId=810, desktopInputLost=WM_APP+28;
enum class PointerAction { wheel, drag, select, focus, overview };
struct PointerEvent {
    PointerAction action;
    Point screen{}, delta{};
    double detents{};
};

class DesktopInput {
    HWND owner_{}, surface_{}, badge_{};
    HINSTANCE instance_{};
    solar::PointerDrag drag_;
    std::function<void(PointerEvent)> input_;
    bool starting_{}, closing_{}, registered_{}, layered_{}, focusOnRelease_{};
    void loseFocus() noexcept;
    static LRESULT CALLBACK procedure(HWND,UINT,WPARAM,LPARAM) noexcept;
public:
    DesktopInput()=default;
    DesktopInput(const DesktopInput&)=delete;
    DesktopInput& operator=(const DesktopInput&)=delete;
    ~DesktopInput();
    void setup(HWND owner,HINSTANCE instance,unsigned key,std::function<void(PointerEvent)> input);
    bool hotkey() const { return registered_; }
    bool active() const { return surface_ && !closing_; }
    bool ownsWindows() const { return surface_!=nullptr; }
    bool hasFocus() const { return surface_ && GetForegroundWindow()==surface_; }
    bool start(std::span<const Rect> areas);
    void stop() noexcept;
    void caption(std::wstring_view selection);
};
}

