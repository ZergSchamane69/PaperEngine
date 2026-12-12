#include "tray.hpp"
#include <algorithm>

namespace paper {
namespace {
constexpr GUID trayId{0x682da6c9,0x1c31,0x430f,{0xba,0x84,0xf1,0x14,0x45,0x34,0x97,0xa1}};
}
Tray::~Tray() { if (data_.hWnd) Shell_NotifyIconW(NIM_DELETE,&data_); }
void Tray::attach(HWND window) {
    data_.cbSize = sizeof(data_);
    data_.hWnd = window;
    data_.guidItem = trayId;
    data_.uID = 1;
    data_.uFlags = NIF_GUID | NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    data_.uCallbackMessage = trayMessage;
    data_.hIcon = LoadIconW(nullptr,IDI_APPLICATION);
    if (!data_.szTip[0]) wcscpy_s(data_.szTip,L"PaperEngine");
    if (Shell_NotifyIconW(NIM_ADD,&data_)) {
        data_.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION,&data_);
    }
}
void Tray::update(std::wstring_view name,bool manual,bool paused) {
    if (name_==name && manual_==manual && paused_==paused) return;
    name_ = name;
    manual_ = manual;
    paused_ = paused;
    const auto caption = L"PaperEngine · "+name_+(paused ? manual ? L" (pausiert)" : L" (wartet)" : L"");
    wcsncpy_s(data_.szTip,caption.c_str(),_TRUNCATE);
    if (data_.hWnd) Shell_NotifyIconW(NIM_MODIFY,&data_);
}
void Tray::notice(std::wstring_view text) const {
    auto message=data_;
    message.uFlags=NIF_GUID|NIF_INFO;
    message.dwInfoFlags=NIIF_INFO;
    wcscpy_s(message.szInfoTitle,L"PaperEngine");
    wcsncpy_s(message.szInfo,std::wstring(text).c_str(),_TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY,&message);
}
TrayAction Tray::menu(bool explorer,bool canInteract,bool interacting,bool hotkey) const {
    const auto menu = CreatePopupMenu();
    if (!menu) return TrayAction::none;
    const auto current = L"Aktuell · "+name_+(paused_ && !manual_ ? L" (wartet)" : L"");
    AppendMenuW(menu,MF_STRING,UINT_PTR(TrayAction::open),L"PaperEngine Manager öffnen");
    AppendMenuW(menu,MF_STRING | MF_DISABLED,0,current.c_str());
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    if (explorer) AppendMenuW(menu,MF_STRING,UINT_PTR(TrayAction::earth),L"Zurück zur Erde");
    if (canInteract) {
        AppendMenuW(menu,MF_STRING,UINT_PTR(TrayAction::interact),
                    interacting ? L"Desktop-Interaktion beenden" : L"Desktop-Interaktion starten");
        if (!hotkey) AppendMenuW(menu,MF_STRING|MF_DISABLED,0,L"Tastenkombination nicht verfügbar");
    }
    AppendMenuW(menu,MF_STRING,UINT_PTR(TrayAction::pause),manual_ ? L"Fortsetzen" : L"Pausieren");
    AppendMenuW(menu,MF_STRING,UINT_PTR(TrayAction::stop),L"PaperEngine beenden");
    POINT cursor{};
    GetCursorPos(&cursor);
    SetForegroundWindow(data_.hWnd);
    const auto choice = TrackPopupMenuEx(menu,TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        cursor.x,cursor.y,data_.hWnd,nullptr);
    DestroyMenu(menu);
    PostMessageW(data_.hWnd,WM_NULL,0,0);
    return static_cast<TrayAction>(choice);
}
}
