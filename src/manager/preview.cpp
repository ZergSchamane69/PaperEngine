#include "preview.hpp"
#include <dwmapi.h>
#include <commctrl.h>
#include <algorithm>
#include <format>
#include <utility>

namespace paper::manager {
Preview::Preview(HWND parent) : parent_(parent) { winCheck(timer_.value!=nullptr,"preview timer"); }
Preview::~Preview() {
    CancelWaitableTimer(timer_.value);
    output_.reset();
    if (window_) DestroyWindow(window_);
}
int Preview::pick(POINTS p) const {
    return picking_ ? picking_->pick(worldPoint(p)) : -1;
}
Point Preview::worldPoint(POINTS p) const {
    return projection_.toWorld({double(p.x),double(p.y)});
}
void Preview::observerSite(std::optional<astro::ObserverSite> site) {
    if (site_==site) return;
    site_=site;
    if (auto* explorer=std::get_if<SolarExplorer>(&source_)) explorer->observerSite(site_);
    redraw_=true;
}
LRESULT CALLBACK Preview::input(HWND window,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data) {
    auto& self=*reinterpret_cast<Preview*>(data);
    const auto pixel=MAKEPOINTS(lp);
    const Point point{double(pixel.x),double(pixel.y)};
    const auto dpi=GetDpiForWindow(window);
    const Point threshold{double(GetSystemMetricsForDpi(SM_CXDRAG,dpi)),
                          double(GetSystemMetricsForDpi(SM_CYDRAG,dpi))};
    switch (msg) {
    case WM_LBUTTONDOWN:
        self.drag_.begin(point);
        SetFocus(window);
        SetCapture(window);
        return 0;
    case WM_MOUSEMOVE:
        if (GetCapture()==window && (wp&MK_LBUTTON))
            if (const auto delta=self.drag_.move(point,threshold))
                SendMessageW(self.parent_,explorerDrag,0,MAKELPARAM(int(delta->x),int(delta->y)));
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture()==window) {
            const bool click=self.drag_.click(point,threshold);
            self.drag_.cancel();
            ReleaseCapture();
            if (click) SendMessageW(self.parent_,explorerPick,0,lp);
        }
        return 0;
    case WM_LBUTTONDBLCLK:
        self.drag_.cancel();
        SendMessageW(self.parent_,explorerPick,1,lp);
        return 0;
    case WM_CANCELMODE:
        if (GetCapture()==window) ReleaseCapture();
        [[fallthrough]];
    case WM_CAPTURECHANGED:
        self.drag_.cancel();
        return 0;
    case WM_MOUSEWHEEL:
        SendMessageW(self.parent_,explorerWheel,wp,lp);
        return 0;
    case WM_RBUTTONUP:
        SendMessageW(self.parent_,explorerContext,0,lp);
        return 0;
    }
    return DefSubclassProc(window,msg,wp,lp);
}
void Preview::resetWindow() {
    output_.reset();
    if (window_) DestroyWindow(std::exchange(window_,nullptr));
    redraw_ = true;
    drawn_.reset();
    picking_.reset();
}
void Preview::place(RECT area, bool visible) {
    coverageDirty_ = true;
    if (area.right-area.left != area_.right-area_.left ||
        area.bottom-area.top != area_.bottom-area_.top) resetWindow();
    area_ = area;
    shown_ = visible;
    if (window_) SetWindowPos(window_,nullptr,area.left,area.top,0,0,
        SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE | (visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
}
bool Preview::covered() const {
    RECT screen = area_;
    MapWindowPoints(parent_,nullptr,reinterpret_cast<POINT*>(&screen),2);
    const auto release = [](HRGN region) { if (region) DeleteObject(region); };
    std::unique_ptr<std::remove_pointer_t<HRGN>,decltype(release)>
        remaining(CreateRectRgnIndirect(&screen),release), part(CreateRectRgn(0,0,0,0),release);
    if (!remaining || !part) return false;
    for (HWND above = GetWindow(parent_,GW_HWNDPREV); above; above = GetWindow(above,GW_HWNDPREV)) {
        if (!IsWindowVisible(above) || IsIconic(above)) continue;
        if (GetWindowLongPtrW(above,GWL_EXSTYLE) & (WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOREDIRECTIONBITMAP))
            continue;
        DWORD cloaked{};
        RECT bounds{}, overlap{};
        if (FAILED(DwmGetWindowAttribute(above,DWMWA_CLOAKED,&cloaked,sizeof(cloaked))) || cloaked ||
            FAILED(DwmGetWindowAttribute(above,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof(bounds))) ||
            !IntersectRect(&overlap,&screen,&bounds)) continue;
        // Leave space for rounded corners and unknown shaped windows.
        if (GetWindowRgn(above,part.get()) != ERROR) continue;
        if (!IsZoomed(above) && !(GetWindowLongPtrW(above,GWL_STYLE) & WS_POPUP)) InflateRect(&bounds,-8,-8);
        SetRectRgn(part.get(),bounds.left,bounds.top,bounds.right,bounds.bottom);
        if (CombineRgn(remaining.get(),remaining.get(),part.get(),RGN_DIFF) == NULLREGION) return true;
    }
    return false;
}
void Preview::select(Selection selection) {
    const auto active = std::chrono::duration_cast<MediaTime>(scheduler_.activeTime(Clock::now()));
    playback_.setSpeed(selection.speed,active);
    theme_ = selection.theme;
    if (selection.updateInPlace) {
        residentBytes_ = selection.residentBytes;
        updateSource(source_,spec_,std::move(selection.spec),playback_.mediaAt(active));
        if (paused_) if (auto* explorer=std::get_if<SolarExplorer>(&source_)) explorer->settle();
    } else if (!selection.sameSource) {
        if (spec_.type!=selection.spec.type || spec_.origin!=selection.spec.origin || spec_.size!=selection.spec.size)
            resetWindow();
        spec_ = std::move(selection.spec);
        source_ = std::move(selection.source);
        if (auto* explorer=std::get_if<SolarExplorer>(&source_)) explorer->observerSite(site_);
        if (usesWorldLayout(spec_.type)) setSourceWorld(source_,world_);
        residentBytes_ = selection.residentBytes;
        if (!selection.preserveMediaTime) playback_.restart(active);
    }
    redraw_ = true;
    failed_ = false;
}
void Preview::world(std::optional<WorldBox> total,std::optional<WorldBox> first) {
    const auto next = total.value_or(previewWorld);
    if (world_.first.x==next.first.x && world_.first.y==next.first.y &&
        world_.last.x==next.last.x && world_.last.y==next.last.y) return;
    world_ = viewport_ = next;
    const auto size = next.mapPoint(next.last);
    // A large empty virtual extent should never dictate the preview's scratch capacity.
    if ((size.x/cellWidth+2)*(size.y/cellHeight+2)>128*1024)
        viewport_ = first.value_or(previewWorld);
    if (usesWorldLayout(spec_.type)) {
        setSourceWorld(source_,world_);
        resetWindow();
    }
}
void Preview::pause(bool paused) { paused_ = paused; }
void Preview::speed(int64_t permille) {
    playback_.setSpeed(permille,std::chrono::duration_cast<MediaTime>(scheduler_.activeTime(Clock::now())));
}
std::optional<Time> Preview::due() const {
    if (!visible_ || paused_ || failed_) return {};
    if (redraw_ || std::holds_alternative<Continuous>(sample_.next)) return scheduler_.deadline();
    if (const auto* next = std::get_if<At>(&sample_.next)) {
        const auto boundary = playback_.activeAtOrAfter(next->time);
        if (boundary < std::chrono::duration_cast<MediaTime>(Clock::duration::max()))
            return scheduler_.clipDeadline(scheduler_.atActiveTime(boundary));
    }
    return {};
}
void Preview::update(bool recalculateCoverage) {
    CancelWaitableTimer(timer_.value);
    const auto now = Clock::now();
    const bool eligible = shown_ && !suspended_ && IsWindowVisible(parent_) && !IsIconic(parent_) &&
        area_.right>area_.left && area_.bottom>area_.top;
    coverageDirty_ |= recalculateCoverage;
    if (eligible && coverageDirty_) {
        obscured_ = covered();
        coverageDirty_ = false;
    }
    const bool visible = visible_ = eligible && !obscured_;
    scheduler_.pause(!visible || paused_,now);
    if (!visible || failed_) return;
    try {
        if (!output_) {
            const int w = area_.right-area_.left, h = area_.bottom-area_.top;
            window_ = CreateWindowExW(0,L"STATIC",L"ASCII preview",WS_CHILD | WS_VISIBLE | SS_BLACKRECT | (spec_.type==SourceType::solarExplorer ? SS_NOTIFY : 0),
                area_.left,area_.top,w,h,parent_,nullptr,GetModuleHandleW(nullptr),nullptr);
            winCheck(window_ != nullptr,"preview window");
            if (spec_.type==SourceType::solarExplorer)
                winCheck(SetWindowSubclass(window_,input,1,reinterpret_cast<DWORD_PTR>(this))!=FALSE,"explorer mouse input");
            BuildTimes times;
            if (!graphics_) graphics_ = std::make_unique<Graphics>(false,times);
            output_ = std::make_unique<Output>(*graphics_,window_,w,h,false,times);
            double scale = std::min(w/960.0,h/540.0);
            double x = 0, y = 0;
            if (usesWorldLayout(spec_.type)) {
                const auto size = viewport_.mapPoint(viewport_.last);
                scale = std::min(w/size.x,h/size.y);
                x = viewport_.first.x-(w/scale-size.x)*.5;
                y = viewport_.first.y-(h/scale-size.y)*.5;
                if ((w/scale/cellWidth+2)*(h/scale/cellHeight+2)>128*1024) {
                    scale = std::max(w/size.x,h/size.y);
                    x = viewport_.first.x+(size.x-w/scale)*.5;
                    y = viewport_.first.y+(size.y-h/scale)*.5;
                }
            } else if (spec_.type==SourceType::torus || spec_.type==SourceType::clip) {
                const auto* clip = std::get_if<Clip>(&source_);
                const double width = double(clip ? clip->asset->width : spec_.size[0])*cellWidth;
                const double height = double(clip ? clip->asset->height : spec_.size[1])*cellHeight;
                scale = std::clamp(std::min(w/(width+cellWidth*4),h/(height+cellHeight*4)),scale*0.5,2.0);
                x = double(spec_.origin[0])*cellWidth-std::max(0.0,(w/scale-width)*0.5);
                y = double(spec_.origin[1])*cellHeight-std::max(0.0,(h/scale-height)*0.5);
            }
            Projection projection{{0,0,w,h},{scale,x,y}};
            projection_ = projection;
            grid_ = Grid(projection.enclosingPixels());
            output_->reserve(grid_,projection);
            scratch_.cells.reserve(cellCount(grid_.cols,grid_.rows));
        }
        const auto active = std::chrono::duration_cast<MediaTime>(scheduler_.activeTime(now));
        const auto deadline = due();
        const bool tick = deadline && now>=*deadline && scheduler_.consume(now);
        if (redraw_ || tick) {
            auto* explorer=std::get_if<SolarExplorer>(&source_);
            const double dpi=GetDpiForWindow(parent_)/96.;
            if (explorer) {
                explorer->annotationScale(.82*dpi/projection_.calibration.scale);
                explorer->previewCoverage(projection_.sceneBounds());
            }
            sample_ = prepare(source_,playback_.mediaAt(active));
            if (redraw_ || drawn_ != sample_.visualId) {
                std::array<GlyphCaption,2*solar::count+sat::limit+3> labels;
                auto count=explorer ? explorer->captions(projection_,std::span(labels).first(labels.size()-2)) : 0;
                std::string scaleCaption;
                if (explorer && !explorer->horizon() && explorer->galaxyField() && area_.right-area_.left>200*dpi) {
                    const bool local=explorer->viewLogKm()<12.;
                    const double unit=local ? galactic::auKm : galactic::lightYearKm;
                    const double unitsPerPixel=explorer->kmPerWorldUnit()/(unit*projection_.calibration.scale);
                    if(unitsPerPixel>0.) {
                        const double currentWidth=rulerLength_/unitsPerPixel;
                        if(rulerInAu_!=local || currentWidth<42.*dpi || currentWidth>136.*dpi) {
                            const double limit=116.*dpi*unitsPerPixel;
                            const double decade=std::pow(10.,std::floor(std::log10(limit)));
                            rulerLength_=decade*(limit>=5*decade ? 5. : limit>=2*decade ? 2. : 1.);
                            rulerInAu_=local;
                        }
                        const double width=rulerLength_/unitsPerPixel;
                        const double baseline=area_.bottom-area_.top-15.*dpi;
                        constexpr uint32_t ink=0x9caec6;
                        labels[count++]={"|------|",{12.*dpi,baseline},float(width/(7*cellWidth)),ink};
                        const int decimals=std::clamp(int(std::ceil(-std::log10(rulerLength_))),0,6);
                        scaleCaption=std::format("{:.{}f} {}",rulerLength_,decimals,local ? "AE" : "Lj");
                        labels[count++]={scaleCaption,{22.*dpi+width,baseline},float(.77*dpi),ink};
                    }
                } else rulerLength_=0.;
                if (output_->draw(grid_,readTile(source_,grid_,scratch_),theme_,std::span(labels).first(count))) {
                    drawn_ = sample_.visualId;
                    if (explorer) picking_=explorer->picking();
                    else picking_.reset();
                }
            }
            redraw_ = false;
        }
        if (const auto next = due()) {
            LARGE_INTEGER wait{};
            const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(*next-Clock::now()).count();
            wait.QuadPart = -std::max<int64_t>(1,ns/100);
            winCheck(SetWaitableTimer(timer_.value,&wait,0,nullptr,nullptr,FALSE)!=FALSE,"arm preview timer");
        }
    } catch (...) {
        resetWindow();
        graphics_.reset();
        failed_ = true;
        throw;
    }
}
}
