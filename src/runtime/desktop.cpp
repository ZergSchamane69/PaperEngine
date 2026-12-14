#include "platform.hpp"
#include <dwmapi.h>
#include <stdexcept>

namespace paper {
static DWORD ownerProcess(HWND h) {
    DWORD pid{};
    GetWindowThreadProcessId(h, &pid);
    return pid;
}
static bool above(HWND higher, HWND lower) {
    if (!higher || !lower) return false;
    for (HWND h = GetWindow(lower, GW_HWNDPREV); h; h = GetWindow(h, GW_HWNDPREV))
        if (h == higher) return true;
    return false;
}
struct ClassicSearch { DWORD explorer; Host host; };
static BOOL CALLBACK classic(HWND top, LPARAM param) {
    auto& s = *reinterpret_cast<ClassicSearch*>(param);
    if (ownerProcess(top) != s.explorer) return TRUE;
    HWND icons = FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr);
    if (!icons) return TRUE;
    HWND back = FindWindowExW(nullptr, top, L"WorkerW", nullptr);
    if (!back || ownerProcess(back) != s.explorer || !IsWindowVisible(back)) return TRUE;
    s.host = {back, icons, back, false, s.explorer};
    return FALSE;
}
Host Host::discover() {
    HWND prog = FindWindowW(L"Progman", nullptr);
    if (!prog || ownerProcess(prog) != ownerProcess(GetShellWindow())) throw std::runtime_error("Explorer Progman unavailable");
    DWORD_PTR reply{};
    winCheck(SendMessageTimeoutW(prog, 0x052C, 0xD, 1, SMTO_ABORTIFHUNG | SMTO_BLOCK, 1000, &reply) != 0,
             "Explorer wallpaper negotiation");
    if (GetWindowLongPtrW(prog, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP) {
        HWND icons = FindWindowExW(prog, nullptr, L"SHELLDLL_DefView", nullptr);
        HWND back = FindWindowExW(prog, nullptr, L"WorkerW", nullptr);
        if (icons && back && above(icons, back) && ownerProcess(icons) == ownerProcess(prog) &&
            ownerProcess(back) == ownerProcess(prog)) return {prog, icons, back, true, ownerProcess(prog)};
        throw std::runtime_error("raised desktop hierarchy unrecognized");
    }
    ClassicSearch search{ownerProcess(prog), {}};
    EnumWindows(classic, reinterpret_cast<LPARAM>(&search));
    if (!search.host.parent) throw std::runtime_error("classic WorkerW unavailable");
    return search.host;
}
bool Host::attached() const {
    if (!parent || !explorer || ownerProcess(GetShellWindow()) != explorer ||
        ownerProcess(parent) != explorer || ownerProcess(icons) != explorer ||
        ownerProcess(background) != explorer) return false;
    if (raised) return GetParent(icons) == parent && GetParent(background) == parent && above(icons,background);
    return parent == background && above(GetAncestor(icons,GA_ROOT),parent);
}
bool Host::valid(HWND view, Rect r) const {
    RECT actual{};
    if (!view || !attached() || !IsWindowVisible(view) ||
        GetParent(view) != parent || !GetWindowRect(view, &actual) ||
        Rect{actual.left, actual.top, actual.right, actual.bottom} != r) return false;
    if (raised) return GetParent(icons) == parent && GetParent(background) == parent &&
                       above(icons, view) && above(view, background);
    return above(GetAncestor(icons, GA_ROOT), parent);
}
void Host::position(HWND view, Rect r) const {
    POINT at{r.left, r.top};
    winCheck(ScreenToClient(parent, &at), "ScreenToClient");
    if (raised) winCheck(SetLayeredWindowAttributes(view, 0, 255, LWA_ALPHA), "opaque wallpaper layer");
    winCheck(SetWindowPos(view, raised ? icons : HWND_BOTTOM, at.x, at.y, r.width(), r.height(),
                          SWP_NOACTIVATE | SWP_SHOWWINDOW), "position wallpaper");
    if (!valid(view, r)) throw std::runtime_error("wallpaper parent, bounds or Z-order check failed");
}
// Conservative sufficient condition. A single ordinary opaque window covers the work area.
static BOOL CALLBACK checkCover(HWND w, LPARAM param) {
    if (!IsWindowVisible(w) || IsIconic(w) || ownerProcess(w) == GetCurrentProcessId()) return TRUE;
    auto ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    if (ex & (WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW)) return TRUE;
    wchar_t name[64]{};
    GetClassNameW(w, name, 64);
    if (wcscmp(name,L"Progman") == 0 || wcscmp(name,L"WorkerW") == 0 || w == GetShellWindow()) return TRUE;
    DWORD cloaked{};
    if (FAILED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked) return TRUE;
    RECT box{};
    if (FAILED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &box, sizeof(box)))) return TRUE;
    auto& result = *reinterpret_cast<std::pair<Rect,bool>*>(param);
    const auto a = result.first;
    if (box.left <= a.left && box.top <= a.top && box.right >= a.right && box.bottom >= a.bottom) {
        result.second = true;
        return FALSE;
    }
    return TRUE;
}
bool covered(const Monitor& m) {
    std::pair<Rect,bool> state{m.work,false};
    EnumWindows(checkCover, reinterpret_cast<LPARAM>(&state));
    return state.second;
}
}
