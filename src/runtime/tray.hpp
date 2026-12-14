#pragma once
#include "platform.hpp"
#include <shellapi.h>

namespace paper {
inline constexpr UINT trayMessage = WM_APP+12;
enum class TrayAction { none, open, pause, stop, interact, earth };
class Tray {
public:
    ~Tray();
    void attach(HWND);
    void update(std::wstring_view name,bool manual,bool paused);
    TrayAction menu(bool explorer,bool canInteract,bool interacting,bool hotkey) const;
    void notice(std::wstring_view text) const;
private:
    NOTIFYICONDATAW data_{};
    std::wstring name_;
    bool manual_{}, paused_{};
};
}
