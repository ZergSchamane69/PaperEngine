#include "desktop_input.hpp"
#include <windowsx.h>
#include <utility>

namespace paper {
namespace {
constexpr wchar_t inputClass[]=L"PaperEngine.Desktop.Input";
constexpr wchar_t badgeClass[]=L"PaperEngine.Desktop.Badge";
constexpr wchar_t instruction[]=L"Desktop-Interaktion   ·   Esc beendet   ·   Pos1: Gesamtsystem";
LRESULT CALLBACK badgeProcedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) noexcept {
    if (msg==WM_NCHITTEST) return HTTRANSPARENT;
    if (msg==WM_MOUSEACTIVATE) return MA_NOACTIVATEANDEAT;
    if (msg==WM_PAINT) {
        PAINTSTRUCT paint{};
        const auto dc=BeginPaint(hwnd,&paint);
        RECT client{};
        GetClientRect(hwnd,&client);
        FillRect(dc,&client,GetSysColorBrush(COLOR_INFOTEXT));
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,GetSysColor(COLOR_INFOBK));
        HFONT prior=SelectFont(dc,GetStockFont(DEFAULT_GUI_FONT));
        wchar_t title[128]{};
        const auto size=GetWindowTextW(hwnd,title,128);
        DrawTextW(dc,title,size,&client,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        SelectFont(dc,prior);
        EndPaint(hwnd,&paint);
        return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
}
DesktopInput::~DesktopInput() {
    stop();
    if (registered_) UnregisterHotKey(owner_,desktopHotkeyId);
}
void DesktopInput::setup(HWND owner,HINSTANCE instance,unsigned key,std::function<void(PointerEvent)> input) {
    owner_=owner;
    instance_=instance;
    input_=std::move(input);
    WNDCLASSW cls{};
    cls.hInstance=instance;
    cls.lpszClassName=inputClass;
    cls.lpfnWndProc=procedure;
    cls.style=CS_DBLCLKS;
    cls.hCursor=LoadCursorW(nullptr,IDC_CROSS);
    winCheck(RegisterClassW(&cls)!=0,"register desktop input");
    cls.lpszClassName=badgeClass;
    cls.lpfnWndProc=badgeProcedure;
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    cls.style=0;
    winCheck(RegisterClassW(&cls)!=0,"register desktop input indicator");
    registered_=key && RegisterHotKey(owner_,desktopHotkeyId,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,key);
}
bool DesktopInput::start(std::span<const Rect> areas) {
    if (areas.empty() || ownsWindows()) return false;
    const auto box=bounds(areas);
    starting_=true;
    const auto prior=GetForegroundWindow();
    const auto createSurface=[&](DWORD style) {
        surface_=CreateWindowExW(WS_EX_TOOLWINDOW|style,inputClass,L"PaperEngine Desktop-Interaktion",
            WS_POPUP,box.left,box.top,box.width(),box.height(),nullptr,nullptr,instance_,this);
        if (!surface_) return false;
        HRGN region=CreateRectRgn(0,0,0,0);
        if (!region) return false;
        bool okay=true;
        for (const auto& area : areas) {
            const HRGN part=CreateRectRgn(area.left-box.left,area.top-box.top,area.right-box.left,area.bottom-box.top);
            okay=part && CombineRgn(region,region,part,RGN_OR)!=ERROR;
            if (part) DeleteObject(part);
            if (!okay) break;
        }
        if (!okay || !SetWindowRgn(surface_,region,FALSE)) {
            DeleteObject(region);
            return false;
        }
        if (layered_ && !SetLayeredWindowAttributes(surface_,0,1,LWA_ALPHA)) return false;
        if (!SetWindowPos(surface_,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW|SWP_NOACTIVATE)) return false;
        SetForegroundWindow(surface_);
        if (!hasFocus()) return false;
        for (const auto& area : areas)
            if (WindowFromPoint({area.left+area.width()/2,area.top+area.height()/2})!=surface_) return false;
        return true;
    };
    if (!createSurface(WS_EX_NOREDIRECTIONBITMAP)) {
        const bool canRetry=hasFocus();
        stop();
        if (!canRetry) return false;
        starting_=true;
        layered_=true;
        if (!createSurface(WS_EX_LAYERED)) { stop(); return false; }
    }
    POINT cursor{};
    GetCursorPos(&cursor);
    auto area=areas.front();
    for (const auto& candidate : areas) {
        if (cursor.x>=candidate.left && cursor.x<candidate.right &&
            cursor.y>=candidate.top && cursor.y<candidate.bottom) { area=candidate; break; }
    }
    badge_=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,badgeClass,instruction,WS_POPUP|WS_BORDER,
        area.left+12,area.top+12,std::min(400,area.width()-24),32,surface_,nullptr,instance_,nullptr);
    if (!badge_ || !hasFocus()) {
        stop();
        if (prior) SetForegroundWindow(prior);
        return false;
    }
    ShowWindow(badge_,SW_SHOWNOACTIVATE);
    starting_=false;
    return true;
}
void DesktopInput::caption(std::wstring_view selection) {
    if (!badge_) return;
    if (selection.empty()) SetWindowTextW(badge_,instruction);
    else SetWindowTextW(badge_,(std::wstring(selection)+L"   ·   Esc beendet   ·   Pos1: Gesamtsystem").c_str());
    InvalidateRect(badge_,nullptr,TRUE);
}
void DesktopInput::loseFocus() noexcept {
    if (starting_ || !active()) return;
    closing_=true;
    drag_.cancel();
    if (GetCapture()==surface_) ReleaseCapture();
    if (badge_) ShowWindow(badge_,SW_HIDE);
    ShowWindow(surface_,SW_HIDE);
    PostMessageW(owner_,desktopInputLost,0,0);
}
void DesktopInput::stop() noexcept {
    const auto surface=std::exchange(surface_,nullptr);
    drag_.cancel();
    if (surface && GetCapture()==surface) ReleaseCapture();
    if (const auto badge=std::exchange(badge_,nullptr)) DestroyWindow(badge);
    if (surface) DestroyWindow(surface);
    closing_=starting_=layered_=false;
}
LRESULT CALLBACK DesktopInput::procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) noexcept {
    auto* self=reinterpret_cast<DesktopInput*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if (msg==WM_NCCREATE) {
        self=static_cast<DesktopInput*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
    }
    if (!self) return DefWindowProcW(hwnd,msg,wp,lp);
    switch (msg) {
    case WM_ERASEBKGND:
        if (self->layered_) {
            RECT client{};
            GetClientRect(hwnd,&client);
            FillRect(reinterpret_cast<HDC>(wp),&client,GetSysColorBrush(COLOR_WINDOW));
        }
        return 1;
    case WM_ACTIVATE:
        if (LOWORD(wp)==WA_INACTIVE || HIWORD(wp)!=0) self->loseFocus();
        break;
    case WM_ACTIVATEAPP:
        if (!wp) self->loseFocus();
        break;
    case WM_CLOSE: case WM_DISPLAYCHANGE: case WM_DPICHANGED:
        self->loseFocus();
        return 0;
    case WM_CANCELMODE:
        if (GetCapture()==hwnd) ReleaseCapture();
        [[fallthrough]];
    case WM_CAPTURECHANGED:
        self->drag_.cancel();
        return 0;
    case WM_KEYDOWN:
        if (wp==VK_ESCAPE) { self->loseFocus(); return 0; }
        if (wp==VK_HOME && self->active()) { self->input_({PointerAction::overview}); return 0; }
        break;
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK: case WM_MOUSEMOVE: case WM_MOUSEWHEEL: {
        if (!self->active() || !self->hasFocus()) return 0;
        POINT physical{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        if (msg!=WM_MOUSEWHEEL && !ClientToScreen(hwnd,&physical)) return 0;
        const Point point{double(physical.x),double(physical.y)};
        const Point threshold{double(GetSystemMetrics(SM_CXDRAG)),double(GetSystemMetrics(SM_CYDRAG))};
        if (msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK) {
            self->focusOnRelease_=msg==WM_LBUTTONDBLCLK;
            self->drag_.begin(point);
            SetCapture(hwnd);
        }
        if (msg==WM_LBUTTONUP && GetCapture()==hwnd) {
            const bool click=self->drag_.click(point,threshold);
            const auto delta=self->drag_.move(point,threshold);
            self->drag_.cancel();
            ReleaseCapture();
            if (click) self->input_({self->focusOnRelease_ ? PointerAction::focus : PointerAction::select,point});
            else if (delta) self->input_({PointerAction::drag,point,*delta});
        }
        if (msg==WM_MOUSEMOVE && GetCapture()==hwnd && (wp&MK_LBUTTON))
            if (const auto delta=self->drag_.move(point,threshold)) self->input_({PointerAction::drag,point,*delta});
        if (msg==WM_MOUSEWHEEL)
            self->input_({PointerAction::wheel,point,{},GET_WHEEL_DELTA_WPARAM(wp)/double(WHEEL_DELTA)});
        return 0;
    }
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
}

