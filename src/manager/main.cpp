#include "preview.hpp"
#include "satellite_dialog.hpp"
#include <format>
#include "time_controls.h"
#include "ephemerides.hpp"
#include "library.hpp"
#include "connection.hpp"
#include "selection_loader.hpp"
#include "location.hpp"
#include "thumbnails.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <wtsapi32.h>
#include <winrt/base.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <mutex>
#include <numbers>
#include <sstream>
#include <utility>

namespace paper::manager {
namespace {
constexpr wchar_t windowClass[] = L"PaperEngine.Manager";
constexpr UINT activateMessage = WM_APP+2, libraryMessage = WM_APP+4, fastPreviewMessage = WM_APP+5;
constexpr UINT_PTR editTimer = 2, desktopTimer = 3, locationTimer = 4;
constexpr COLORREF background=RGB(14,16,20), surface=RGB(19,23,29),
    rail=RGB(11,13,16), chrome=RGB(16,19,24), canvas=RGB(6,8,12),
    line=RGB(37,44,52), hover=RGB(28,38,47), pressed=RGB(40,55,68),
    foreground=RGB(235,239,243), secondary=RGB(165,178,190), accent=RGB(174,209,230);
void fill(HDC dc,const RECT& rect,COLORREF color) {
    SetDCBrushColor(dc,color);
    FillRect(dc,&rect,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
void titleBar(HWND window,bool dark) {
    const BOOL enabled=dark;
    DwmSetWindowAttribute(window,DWMWA_USE_IMMERSIVE_DARK_MODE,&enabled,sizeof(enabled));
    const COLORREF caption=dark ? chrome : DWMWA_COLOR_DEFAULT;
    const COLORREF text=dark ? foreground : DWMWA_COLOR_DEFAULT;
    DwmSetWindowAttribute(window,DWMWA_CAPTION_COLOR,&caption,sizeof(caption));
    DwmSetWindowAttribute(window,DWMWA_TEXT_COLOR,&text,sizeof(text));
}
enum Id {
    pauseId=100, listId, importId, favoriteId, sortId, onlyFavoritesId,
    libraryId, monitorsId, generalId, applyId, resetId, speedId, sliderId, fpsId, fgId, bgId,
    rampId, originId, sizeId, loopId, liveId, presetNameId, savePresetId,
    connectId, desktopPauseId, exitId, profileId, profileApplyId, mapModeId,
    parameterId, valueId, valueSliderId, valueChoiceId, valueCheckId, fgPickerId, bgPickerId,
    paletteId, defaultsId, duplicateId, destinationId, focusId, earthId, systemId, astroId,
    explorerPageId, parametersPageId, wallpaperPageId, inlineFactorId, inlineBackId,
    inlinePauseId, inlineForwardId, inlineNowId, satellitesId, eventsId, siteId
};
enum class Page { explorer, library, parameters, wallpaper, monitors, general };
constexpr int sidebarWidth=148;
constexpr std::array navigation{
    std::pair{explorerPageId,Page::explorer}, std::pair{libraryId,Page::library},
    std::pair{parametersPageId,Page::parameters}, std::pair{wallpaperPageId,Page::wallpaper},
    std::pair{generalId,Page::general}};
constexpr std::array<const wchar_t*,8> timeFactors{L"0.1",L"1",L"10",L"100",L"1000",L"10000",L"100000",L"1000000"};
HWND eventTarget{};
bool eventQueued{};

auto str(std::wstring_view value) { return json::JsonValue::CreateStringValue(value); }
auto num(double value) { return json::JsonValue::CreateNumberValue(value); }
auto flag(bool value) { return json::JsonValue::CreateBooleanValue(value); }
std::wstring textOf(HWND window) {
    const int size = GetWindowTextLengthW(window);
    std::wstring value(size_t(size)+1,L'\0');
    GetWindowTextW(window,value.data(),size+1);
    value.resize(size);
    return value;
}
void caption(HWND window,std::wstring_view text) {
    if (textOf(window)!=text) SetWindowTextW(window,std::wstring(text).c_str());
}
std::wstring errorText() {
    try { throw; }
    catch (const winrt::hresult_error& error) { return std::wstring(error.message()); }
    catch (const std::exception& error) { return std::wstring(winrt::to_hstring(error.what())); }
    catch (...) { return L"Unbekannter Fehler."; }
}
int64_t integer(std::wstring_view text,int64_t minimum,int64_t maximum) {
    size_t end{};
    const auto parsed = std::stoll(std::wstring(text),&end);
    if (end!=text.size() || parsed<minimum || parsed>maximum) throw std::invalid_argument("Zahl außerhalb des gültigen Bereichs");
    return parsed;
}
json::JsonArray pair(std::wstring_view text,int minimum) {
    const auto split = text.find(L',');
    if (split==text.npos) throw std::invalid_argument("Zwei Zellkoordinaten durch Komma trennen");
    json::JsonArray result;
    result.Append(num(double(integer(text.substr(0,split),minimum,INT_MAX))));
    result.Append(num(double(integer(text.substr(split+1),minimum,INT_MAX))));
    return result;
}
std::wstring pairText(const json::JsonObject& obj,std::wstring_view key,int x,int y) {
    if (!obj.HasKey(key)) return std::to_wstring(x)+L", "+std::to_wstring(y);
    const auto pair = obj.GetNamedArray(key);
    return std::to_wstring(int(pair.GetNumberAt(0)))+L", "+std::to_wstring(int(pair.GetNumberAt(1)));
}
std::wstring kilometres(double value) {
    auto digits=std::to_wstring(std::llround(value));
    const int first=digits.front()==L'-';
    for (int i=int(digits.size())-3;i>first;i-=3) digits.insert(size_t(i),1,L'\u202f');
    return digits+L" km";
}
const wchar_t* simulationMode(const GeneratorParams& p,double day) {
    if (p.realTime) return L"Echtzeit";
    if (p.daysPerSecond==0) return L"Pause";
    if (std::abs(day)>=astro::dayLimit) return L"Zeitgrenze";
    return p.daysPerSecond<0 ? L"Rückwärts" : L"Vorwärts";
}
std::wstring timeFactor(const GeneratorParams& p) {
    wchar_t result[32]{};
    swprintf_s(result,L"%.6g",p.realTime || p.daysPerSecond==0 ? 1. : std::abs(p.daysPerSecond)*86400.);
    return result;
}
double decimal(std::wstring value) {
    std::replace(value.begin(),value.end(),L',',L'.');
    const auto narrow = utf8(value);
    double result{};
    const auto [end,error] = std::from_chars(narrow.data(),narrow.data()+narrow.size(),result);
    if (error!=std::errc{} || end!=narrow.data()+narrow.size() || !std::isfinite(result))
        throw std::invalid_argument("Bitte eine gültige Zahl eingeben");
    return result;
}
void CALLBACK windowEvent(HWINEVENTHOOK,DWORD event,HWND window,LONG object,LONG child,DWORD,DWORD) {
    if (!eventTarget || eventQueued || !window || child!=CHILDID_SELF || object!=OBJID_WINDOW) return;
    const bool relevant = event==EVENT_SYSTEM_FOREGROUND || event==EVENT_SYSTEM_MINIMIZESTART ||
        event==EVENT_SYSTEM_MINIMIZEEND || (event>=EVENT_OBJECT_CREATE && event<=EVENT_OBJECT_REORDER) ||
        event==EVENT_OBJECT_LOCATIONCHANGE || event==EVENT_OBJECT_CLOAKED || event==EVENT_OBJECT_UNCLOAKED;
    if (relevant && (event==EVENT_OBJECT_DESTROY || GetAncestor(window,GA_ROOT)==window))
        eventQueued = PostMessageW(eventTarget,previewVisibility,0,0)!=FALSE;
}
class Manager {
    HWND hwnd_{}, title_{}, status_{}, heading_{}, detail_{}, list_{}, mapText_{}, generalText_{};
    HWND timeDialog_{}, eventWindow_{}, siteWindow_{}, focusLabel_{}, hotButton_{}, pageTitle_{}, sceneStatus_{};
    std::optional<astro::ObserverSite> manualSite_;
    WindowsLocation windowsLocation_;
    std::optional<astro::EventId> activeEvent_;
    HWND objectName_{}, objectType_{}, objectPosition_{}, objectSource_{}, about_{};
    std::array<HWND,4> objectValues_{}, objectLabels_{};
    HWND inlineInstant_{}, inlineMode_{}, targetLabel_{}, stellarEpoch_{};
    bool saveInstant_=true;
    int resumeTimeAction_=IDC_FORWARD;
    std::optional<double> shownTimeRate_;
    std::map<int,HWND> controls_;
    std::map<int,HWND> labels_;
    std::vector<HWND> pageControls_, placed_;
    HFONT font_{}, titleFont_{}, subheadFont_{};
    HBRUSH background_ = CreateSolidBrush(background), surface_ = CreateSolidBrush(surface),
           chrome_ = CreateSolidBrush(chrome), rail_ = CreateSolidBrush(rail);
    std::array<HWINEVENTHOOK,4> hooks_{};
    HIMAGELIST thumbnails_{};
    std::map<std::wstring,int> thumbnailIndices_;
    bool thumbnailPending_{};
    std::unique_ptr<Preview> preview_;
    std::unique_ptr<Connection> connection_;
    Settings previewSettings_;
    std::unique_ptr<SelectionLoader> loader_;
    std::vector<Item> items_;
    std::vector<std::pair<std::wstring,std::wstring>> profiles_;
    std::vector<size_t> visible_;
    std::optional<size_t> chosen_;
    std::wstring sourceType_ = L"wave", selectedKey_;
    const GeneratorDesc* editor_{};
    std::vector<std::wstring> parameterText_;
    bool pendingLive_{};
    bool fastPreviewPosted_{}, fastPreviewRequested_{};
    json::JsonObject state_{nullptr}, base_{nullptr};
    json::JsonArray views_;
    std::wstring inFlight_, unconfirmed_;
    bool connected_{}, dirty_{}, suppressed_{}, dark_ = true, stopping_{}, valid_ = true, locked_{};
    bool activateWhenConnected_{};
    uint64_t loadId_{}, editId_{}, sentEdit_{};
    Page page_ = Page::library;
    RECT mapArea_{}, stageArea_{}, infoArea_{};
    Time nextReadout_{};
    UINT dpi_ = 96;
    struct LibraryResult {
        std::vector<Item> items;
        std::vector<std::pair<std::wstring,std::wstring>> profiles;
        std::wstring selected, error;
        bool refresh;
    };
    std::mutex libraryMutex_;
    std::optional<LibraryResult> libraryResult_;
    std::jthread libraryWorker_;
    bool libraryBusy_{};

public:
    ~Manager() {
        windowsLocation_.stop();
        eventTarget = nullptr;
        for (auto hook : hooks_) if (hook) UnhookWinEvent(hook);
        if (libraryWorker_.joinable()) {
            CancelSynchronousIo(libraryWorker_.native_handle());
            libraryWorker_.join();
        }
        connection_.reset();
        loader_.reset();
        preview_.reset();
        if (thumbnails_) ImageList_Destroy(thumbnails_);
        if (font_) DeleteObject(font_);
        if (titleFont_) DeleteObject(titleFont_);
        if (subheadFont_) DeleteObject(subheadFont_);
        DeleteObject(background_);
        DeleteObject(surface_);
        DeleteObject(chrome_);
        DeleteObject(rail_);
    }
    int run(HINSTANCE instance,int show) {
        WNDCLASSW wc{};
        wc.hInstance = instance;
        wc.lpszClassName = windowClass;
        wc.lpfnWndProc = procedure;
        wc.hCursor = LoadCursorW(nullptr,IDC_ARROW);
        wc.hIcon = LoadIconW(nullptr,IDI_APPLICATION);
        winCheck(RegisterClassW(&wc)!=0,"manager class");
        hwnd_ = CreateWindowExW(WS_EX_CONTROLPARENT,windowClass,L"PaperEngine Manager",WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
            CW_USEDEFAULT,CW_USEDEFAULT,1280,850,nullptr,nullptr,instance,this);
        winCheck(hwnd_!=nullptr,"create Manager");
        preview_ = std::make_unique<Preview>(hwnd_);
        manualSite_=control::readObserverSite(control::storeRoot());
        preview_->observerSite(manualSite_);
        connection_ = std::make_unique<Connection>(hwnd_);
        loader_ = std::make_unique<SelectionLoader>(previewSettings_,hwnd_);
        WTSRegisterSessionNotification(hwnd_,NOTIFY_FOR_THIS_SESSION);
        ShowWindow(hwnd_,show);
        libraryJob();
        layout();
        refresh();
        for (;;) {
            MSG message{};
            while (PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
                if (message.message==WM_QUIT) return static_cast<int>(message.wParam);
                if (message.message==WM_MOUSEWHEEL && isExplorer() && preview_->window()) {
                    const auto point=MAKEPOINTS(message.lParam);
                    if (WindowFromPoint({point.x,point.y})==preview_->window()) {
                        SendMessageW(hwnd_,explorerWheel,message.wParam,message.lParam);
                        continue;
                    }
                }
                if (message.message==WM_KEYDOWN && message.wParam==VK_RETURN && isExplorer()) {
                    const auto box=at(destinationId);
                    if ((message.hwnd==box || IsChild(box,message.hwnd)) &&
                        !SendMessageW(box,CB_GETDROPPEDSTATE,0,0)) {
                        SendMessageW(hwnd_,WM_COMMAND,MAKEWPARAM(focusId,BN_CLICKED),LPARAM(at(focusId)));
                        continue;
                    }
                }
                if (timeDialog_ && IsDialogMessageW(timeDialog_,&message)) continue;
                if (eventWindow_ && IsDialogMessageW(eventWindow_,&message)) continue;
                if (siteWindow_ && IsDialogMessageW(siteWindow_,&message)) continue;
                if (!IsDialogMessageW(hwnd_,&message)) {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
            }
            const auto timer = preview_ ? preview_->frameTimer() : nullptr;
            const auto wake = MsgWaitForMultipleObjectsEx(timer ? 1 : 0,&timer,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            if (timer && wake==WAIT_OBJECT_0) refresh();
            winCheck(wake!=WAIT_FAILED,"manager wait");
        }
    }

private:
    int dip(int value) const { return MulDiv(value,dpi_,96); }
    HWND at(int id) const { return controls_.at(id); }
    const Item* item() const { return chosen_ ? &items_.at(*chosen_) : nullptr; }
    static std::wstring_view key(const Item& item) { return item.preset.empty() ? item.id : item.preset; }
    bool checked(int id) const { return SendMessageW(at(id),BM_GETCHECK,0,0)==BST_CHECKED; }
    void check(int id,bool enabled) { SendMessageW(at(id),BM_SETCHECK,enabled ? BST_CHECKED : BST_UNCHECKED,0); }
    int choice(int id) const { return int(SendMessageW(at(id),CB_GETCURSEL,0,0)); }
    void choose(int id,int index) { SendMessageW(at(id),CB_SETCURSEL,index,0); }
    void status(std::wstring_view value) { caption(status_,value); }
    HWND control(const wchar_t* cls,const wchar_t* text,DWORD style,int id=0,std::optional<Page> page={}) {
        HWND window = CreateWindowExW(0,cls,text,WS_CHILD | WS_VISIBLE | style,0,0,0,0,hwnd_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        winCheck(window!=nullptr,"create manager control");
        if (id) controls_[id] = window;
        if (page) pageControls_.push_back(window);
        return window;
    }
    HWND label(const wchar_t* text,Page page) { return control(L"STATIC",text,SS_LEFT,0,page); }
    static LRESULT CALLBACK buttonHover(HWND window,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data) {
        auto& self=*reinterpret_cast<Manager*>(data);
        if (msg==WM_MOUSEMOVE && self.hotButton_!=window) {
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0};
            if (TrackMouseEvent(&track)) {
                if (const auto previous=std::exchange(self.hotButton_,window)) InvalidateRect(previous,nullptr,FALSE);
                InvalidateRect(window,nullptr,FALSE);
            }
        } else if ((msg==WM_MOUSELEAVE || msg==WM_NCDESTROY) && self.hotButton_==window) {
            self.hotButton_=nullptr;
            if (msg==WM_MOUSELEAVE) InvalidateRect(window,nullptr,FALSE);
        }
        return DefSubclassProc(window,msg,wp,lp);
    }
    void watchButton(HWND window) {
        SetWindowSubclass(window,buttonHover,1,reinterpret_cast<DWORD_PTR>(this));
    }
    void addButton(int id,const wchar_t* text,std::optional<Page> page={},bool checkBox=false) {
        const auto button=control(L"BUTTON",text,WS_TABSTOP | (checkBox ? BS_AUTOCHECKBOX : BS_OWNERDRAW),id,page);
        if (!checkBox) watchButton(button);
    }
    void addEdit(int id,const wchar_t* text,int limit) {
        labels_[id] = label(text,Page::library);
        auto edit = control(L"EDIT",L"",WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL,id,Page::library);
        SendMessageW(edit,EM_SETLIMITTEXT,limit,0);
    }
    void addCombo(int id,std::initializer_list<const wchar_t*> values,Page page,bool editable=false) {
        const DWORD style = editable ? CBS_DROPDOWN | CBS_AUTOHSCROLL
                                     : CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS;
        auto combo = control(WC_COMBOBOXW,L"",WS_TABSTOP | style | WS_VSCROLL,id,page);
        for (auto value : values) SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(value));
        choose(id,0);
    }
    void create() {
        title_ = control(L"STATIC",L"PaperEngine",SS_LEFT);
        addButton(explorerPageId,L"◎   &Explorer");
        addButton(libraryId,L"▤   &Bibliothek");
        addButton(parametersPageId,L"≡   &Parameter");
        addButton(wallpaperPageId,L"▣   &Wallpaper");
        addButton(generalId,L"⚙   Ei&nstellungen");
        addButton(monitorsId,L"Monitorprofil",Page::general);
        status_ = control(L"STATIC",L"Verbindung zur Runtime wird geprüft …",SS_LEFT | SS_ENDELLIPSIS | SS_CENTERIMAGE);
        sceneStatus_ = control(L"STATIC",L"",SS_RIGHT | SS_ENDELLIPSIS | SS_CENTERIMAGE);
        pageTitle_ = label(L"Einstellungen",Page::general);
        about_ = label(L"PaperEngine " PAPER_VERSION_W L" · Windows x64",Page::general);
        list_ = control(WC_LISTVIEWW,L"Wallpaper",WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL |
            LVS_SHOWSELALWAYS | LVS_NOCOLUMNHEADER,listId,Page::library);
        ListView_SetExtendedListViewStyle(list_,LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        LVCOLUMNW column{LVCF_WIDTH}; column.cx = 180;
        ListView_InsertColumn(list_,0,&column);
        addCombo(sortId,{L"Name",L"Typ"},Page::library);
        addButton(onlyFavoritesId,L"Nur Favoriten",Page::library,true);
        addButton(importId,L"Clip importieren",Page::library);
        addButton(favoriteId,L"Favorit",Page::library);
        heading_ = control(L"STATIC",L"Welle",SS_LEFT | SS_ENDELLIPSIS | SS_CENTERIMAGE,0,Page::library);
        detail_ = control(L"STATIC",L"Prozedural",SS_LEFT | SS_ENDELLIPSIS | SS_CENTERIMAGE,0,Page::library);
        focusLabel_ = control(L"STATIC",L"",SS_RIGHT | SS_ENDELLIPSIS | SS_CENTERIMAGE,0,Page::library);
        objectName_ = label(L"",Page::explorer);
        objectType_ = label(L"",Page::explorer);
        constexpr const wchar_t* metrics[]{L"Durchmesser",L"Rotation",L"Umlaufzeit",L""};
        for (size_t i=0;i<std::size(metrics);++i) {
            objectLabels_[i]=label(metrics[i],Page::explorer);
            objectValues_[i]=control(L"STATIC",L"",SS_RIGHT | SS_CENTERIMAGE,0,Page::explorer);
        }
        objectPosition_ = label(L"",Page::explorer);
        objectSource_ = label(L"",Page::explorer);
        inlineInstant_ = control(L"STATIC",L"",SS_LEFT | SS_CENTERIMAGE,0,Page::explorer);
        inlineMode_ = control(L"STATIC",L"",SS_LEFT | SS_CENTERIMAGE,0,Page::explorer);
        stellarEpoch_ = control(L"STATIC",L"",SS_LEFT | SS_CENTERIMAGE,0,Page::explorer);
        targetLabel_=label(L"Ziel",Page::explorer);
        addCombo(inlineFactorId,{},Page::explorer,true);
        for (auto value : timeFactors)
            SendMessageW(at(inlineFactorId),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(value));
        choose(inlineFactorId,1);
        addButton(inlineBackId,L"‹ Rückwärts",Page::explorer);
        addButton(inlinePauseId,L"Pause",Page::explorer);
        addButton(inlineForwardId,L"Vorwärts ›",Page::explorer);
        addButton(inlineNowId,L"Jetzt",Page::explorer);
        labels_[inlineFactorId]=label(L"Zeitfaktor ×",Page::explorer);
        addButton(pauseId,L"Vorschau pausieren",Page::library);
        labels_[sliderId] = label(L"Tempo",Page::library);
        control(TRACKBAR_CLASSW,L"Vorschautempo",WS_TABSTOP | TBS_NOTICKS,sliderId,Page::library);
        SendMessageW(at(sliderId),TBM_SETRANGE,TRUE,MAKELONG(250,3000));
        SendMessageW(at(sliderId),TBM_SETPOS,TRUE,1000);
        addEdit(speedId,L"‰",16);
        labels_[fpsId] = label(L"Desktop-FPS",Page::library);
        addCombo(fpsId,{L"15",L"24",L"30",L"45",L"60",L"75",L"90",L"120",L"144",L"165",L"180",L"240",L"360"},Page::library,true);
        addEdit(fgId,L"Vordergrund",7);
        addEdit(bgId,L"Hintergrund",7);
        addEdit(originId,L"Zellursprung X, Y",30);
        addCombo(parameterId,{},Page::library);
        control(L"EDIT",L"",WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL,valueId,Page::library);
        SendMessageW(at(valueId),EM_SETLIMITTEXT,95,0);
        control(TRACKBAR_CLASSW,L"Parameterwert",WS_TABSTOP | TBS_NOTICKS,valueSliderId,Page::library);
        addCombo(valueChoiceId,{},Page::library);
        addButton(valueCheckId,L"Ein",Page::library,true);
        addButton(fgPickerId,L"…",Page::library);
        addButton(bgPickerId,L"…",Page::library);
        addCombo(paletteId,{L"Farbpalette",L"Nordlicht",L"Blaue Stunde",L"Glut",L"Monochrom"},Page::library);
        addButton(satellitesId,L"Satelliten …",Page::explorer);
        addButton(eventsId,L"Ereignisse …",Page::explorer);
        addButton(siteId,L"Mein Standort …",Page::explorer);
        addCombo(destinationId,{},Page::library,true);
        SendMessageW(at(destinationId),CB_LIMITTEXT,100,0);
        COMBOBOXINFO destinationInfo{sizeof(COMBOBOXINFO)};
        if(GetComboBoxInfo(at(destinationId),&destinationInfo))
            SendMessageW(destinationInfo.hwndItem,EM_SETCUEBANNER,FALSE,LPARAM(L"Name oder HIP-ID"));
        for (auto name : generator(SourceType::solarExplorer)->fields.front().choices)
            SendMessageW(at(destinationId),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.data()));
        for(int target=1;target<galactic::count;++target) {
            const auto label=winrt::to_hstring(galactic::object(target).name);
            const auto row=SendMessageW(at(destinationId),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
            SendMessageW(at(destinationId),CB_SETITEMDATA,row,galactic::pickId(target));
        }
        addButton(focusId,L"Fokussieren",Page::library);
        addButton(earthId,L"Zur Erde",Page::library);
        addButton(systemId,L"Gesamtes System",Page::library);
        addButton(astroId,L"Datum / Zeit …",Page::library);
        addButton(defaultsId,L"Standardwerte",Page::library);
        addButton(duplicateId,L"Duplizieren",Page::library);
        addButton(loopId,L"Schleife",Page::library,true);
        addButton(liveId,L"Am Desktop bearbeiten",Page::library,true);
        addButton(resetId,L"Zurücksetzen",Page::library);
        addEdit(presetNameId,L"Presetname",128);
        addButton(savePresetId,L"Preset speichern",Page::library);
        addButton(applyId,L"Aktivieren",Page::library);
        addCombo(mapModeId,{L"Kalibrierte Bildflächen",L"Windows-Anordnung"},Page::monitors);
        mapText_ = label(L"Die Runtime liefert die Monitoranordnung.",Page::monitors);
        addCombo(profileId,{L"Aktives Profil"},Page::monitors);
        addButton(profileApplyId,L"Profil übernehmen",Page::monitors);
        generalText_ = label(L"",Page::general);
        addButton(connectId,L"Desktop starten",Page::general);
        addButton(desktopPauseId,L"Desktop pausieren",Page::general);
        addButton(exitId,L"PaperEngine beenden",Page::general);
    }
    void theme() {
        HIGHCONTRASTW contrast{sizeof(contrast)};
        dark_ = !(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0) &&
            (contrast.dwFlags & HCF_HIGHCONTRASTON));
        titleBar(hwnd_,dark_);
        if (timeDialog_) {
            titleBar(timeDialog_,dark_);
            RedrawWindow(timeDialog_,nullptr,nullptr,RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        }
        ListView_SetBkColor(list_,dark_ ? rail : GetSysColor(COLOR_WINDOW));
        ListView_SetTextBkColor(list_,dark_ ? rail : GetSysColor(COLOR_WINDOW));
        ListView_SetTextColor(list_,dark_ ? foreground : GetSysColor(COLOR_WINDOWTEXT));
        InvalidateRect(hwnd_,nullptr,TRUE);
        RedrawWindow(hwnd_,nullptr,nullptr,RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
    void fonts() {
        NONCLIENTMETRICSW metrics{sizeof(metrics)};
        if (!SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS,sizeof(metrics),&metrics,0,dpi_)) return;
        const auto normal = CreateFontIndirectW(&metrics.lfMessageFont);
        metrics.lfMessageFont.lfWeight = FW_SEMIBOLD;
        metrics.lfMessageFont.lfHeight = -dip(15);
        const auto subhead=CreateFontIndirectW(&metrics.lfMessageFont);
        metrics.lfMessageFont.lfHeight = -dip(23);
        const auto title = CreateFontIndirectW(&metrics.lfMessageFont);
        for (auto child=GetWindow(hwnd_,GW_CHILD); child; child=GetWindow(child,GW_HWNDNEXT)) {
            const auto font=child==heading_ || child==objectName_ || child==pageTitle_ ? title :
                child==title_ || child==inlineInstant_ ? subhead : normal;
            SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
        }
        for (auto id : {sortId,parameterId,valueChoiceId,paletteId,destinationId,mapModeId,profileId}) {
            SendMessageW(at(id),CB_SETITEMHEIGHT,0,dip(23));
            SendMessageW(at(id),CB_SETITEMHEIGHT,WPARAM(-1),dip(20));
        }
        if (timeDialog_) SendDlgItemMessageW(timeDialog_,IDC_INSTANT,WM_SETFONT,reinterpret_cast<WPARAM>(title),TRUE);
        if (font_) DeleteObject(font_);
        if (titleFont_) DeleteObject(titleFont_);
        if (subheadFont_) DeleteObject(subheadFont_);
        font_ = normal;
        titleFont_ = title;
        subheadFont_=subhead;
        const auto previous = thumbnails_;
        thumbnails_ = ImageList_Create(dip(42),dip(24),ILC_COLOR32,1,16);
        ListView_SetImageList(list_,thumbnails_,LVSIL_SMALL);
        if (previous) ImageList_Destroy(previous);
        thumbnailIndices_.clear();
        thumbnailPending_ = true;
    }
    void move(HWND window,int x,int y,int width,int height,bool visible=true) {
        if (visible) placed_.push_back(window);
        SetWindowPos(window,nullptr,dip(x),dip(y),dip(std::max(0,width)),dip(std::max(0,height)),
            SWP_NOZORDER | SWP_NOACTIVATE | (visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    }
    void fitLibraryColumn() {
        RECT area{};
        GetClientRect(list_,&area);
        ListView_SetColumnWidth(list_,0,std::max<LONG>(0,area.right-1));
    }
    bool showsPreview() const { return page_!=Page::monitors && page_!=Page::general; }
    void layoutEditor(int x,int y,int width) {
        const auto field=[&](int id,int offset,int size,bool visible=true) {
            move(labels_.at(id),x+offset,y,size,18,visible);
            move(at(id),x+offset,y+20,size,26,visible);
        };
        const bool clip=sourceType_==L"clip";
        field(fgId,0,84); field(bgId,130,84);
        move(at(fgPickerId),x+88,y+20,26,26);
        move(at(bgPickerId),x+218,y+20,26,26);
        move(at(paletteId),x+263,y+20,138,150,editor_!=nullptr);
        field(originId,263,141,clip);
        move(at(loopId),x+420,y+20,106,26,clip);
        const auto* param=selectedParameter();
        const bool enumeration=param && !param->choices.empty();
        const bool toggle=param && std::holds_alternative<bool GeneratorParams::*>(param->member);
        const bool slider=param && param->step>0 && !enumeration && !toggle;
        move(at(parameterId),x,y+57,190,224,editor_!=nullptr);
        move(at(valueId),x+202,y+57,slider ? 86 : 224,26,param && !enumeration && !toggle);
        move(at(valueSliderId),x+301,y+57,std::min(250,width-308),28,slider);
        move(at(valueChoiceId),x+202,y+57,182,164,enumeration);
        move(at(valueCheckId),x+202,y+57,100,26,toggle);
        move(at(defaultsId),x,y+91,124,29,editor_!=nullptr);
    }
    void layout() {
        if (!preview_ || IsIconic(hwnd_)) return;
        placed_.clear();
        infoArea_=stageArea_={};
        nextReadout_=Time{};
        RECT client{};
        GetClientRect(hwnd_,&client);
        const int w=MulDiv(client.right,96,dpi_), h=MulDiv(client.bottom,96,dpi_);
        const int left=sidebarWidth+18, right=w-20;
        move(title_,14,17,sidebarWidth-26,32);
        for (size_t i=0;i<navigation.size();++i) {
            const auto id=navigation[i].first;
            move(at(id),10,70+int(i)*39,sidebarWidth-20,34);
            InvalidateRect(at(id),nullptr,FALSE);
        }
        move(status_,16,h-33,w-388,32);
        move(sceneStatus_,w-362,h-33,344,32);
        if (!showsPreview()) {
            preview_->place({},false);
            if (page_==Page::monitors) {
                caption(pageTitle_,L"Monitorprofil");
                move(pageTitle_,left,20,right-left,34);
                move(at(mapModeId),left,72,200,132);
                move(at(profileId),right-360,72,194,144);
                move(at(profileApplyId),right-156,72,156,29);
                mapArea_={dip(left),dip(116),dip(right),dip(std::max(250,h/2))};
                move(mapText_,left,std::max(262,h/2+12),right-left,h/2-48);
            } else {
                caption(pageTitle_,L"Einstellungen");
                move(pageTitle_,left,20,right-left,34);
                move(generalText_,left,70,right-left,132);
                move(at(connectId),left,211,148,32);
                move(at(desktopPauseId),left+158,211,148,32);
                move(at(exitId),left+316,211,158,32);
                move(at(monitorsId),left,259,148,32);
                move(about_,left,311,right-left,22);
            }
        } else {
            const bool library=page_==Page::library, explorer=page_==Page::explorer;
            const bool parameters=page_==Page::parameters;
            const bool info=explorer && isExplorer() && w>=1080;
            const int x=library ? left+238 : left;
            const int stageRight=info ? right-244 : right;
            const int width=stageRight-x;
            const int bottom=h-(explorer ? 157 : parameters ? 196 : library ? 115 : 149);
            if (library) {
                move(at(sortId),left,24,80,105);
                move(at(onlyFavoritesId),left+92,24,134,26);
                move(list_,left,60,220,h-146);
                fitLibraryColumn();
                move(at(importId),left,h-76,121,30);
                move(at(favoriteId),left+128,h-76,92,30);
            }
            move(heading_,x,18,explorer && width>=520 ? 220 : width-(explorer ? 132 : 0),33);
            move(stellarEpoch_,x+227,23,162,25,explorer && width>=520);
            move(detail_,x,52,std::max(0,width-(explorer ? 354 : 0)),20);
            move(at(satellitesId),stageRight-107,47,107,25,explorer && isExplorer());
            move(at(eventsId),stageRight-221,47,107,25,explorer && isExplorer());
            move(at(siteId),stageRight-342,47,114,25,explorer && isExplorer());
            move(focusLabel_,stageRight-132,20,132,27,explorer);
            constexpr int stageTop=80;
            stageArea_={dip(x),dip(stageTop),dip(stageRight),dip(bottom)};
            preview_->place({stageArea_.left+1,stageArea_.top+1,stageArea_.right-1,stageArea_.bottom-1},true);
            const int toolY=bottom+9, actionY=h-75;
            move(at(applyId),stageRight-110,actionY,110,30);
            move(at(resetId),stageRight-221,actionY,104,30);
            if (info) {
                const int panel=right-230, content=panel+14;
                infoArea_={dip(panel),dip(stageTop),dip(right),dip(bottom)};
                move(objectName_,content,stageTop+12,201,30);
                move(objectType_,content,stageTop+48,201,20);
                for (int i=0;i<int(objectLabels_.size());++i) {
                    const int y=stageTop+84+i*26;
                    move(objectLabels_[i],content,y+3,103,23);
                    move(objectValues_[i],content+106,y,95,22);
                }
                move(objectPosition_,content,stageTop+211,201,92);
                move(objectSource_,content,bottom-41,201,31);
            }
            if (explorer) {
                move(targetLabel_,x,toolY+5,35,21);
                const int targetWidth=std::clamp(width-445,122,186);
                move(at(destinationId),x+39,toolY,targetWidth,244);
                move(at(focusId),x+45+targetWidth,toolY,92,27);
                move(at(earthId),x+143+targetWidth,toolY,76,27);
                move(at(systemId),x+225+targetWidth,toolY,110,27);
                move(at(pauseId),stageRight-140,toolY,140,27,width>=475+targetWidth);
                move(inlineInstant_,x,toolY+37,208,25);
                move(at(inlineBackId),x+214,toolY+37,83,27);
                move(at(inlinePauseId),x+303,toolY+37,82,27);
                move(at(inlineForwardId),x+391,toolY+37,82,27);
                move(at(inlineNowId),x+479,toolY+37,54,27);
                move(at(astroId),x+539,toolY+37,99,27);
                move(labels_.at(inlineFactorId),x,actionY+6,72,21);
                move(at(inlineFactorId),x+78,actionY,93,185);
                move(inlineMode_,x+181,actionY+3,std::max(0,width-410),25);
            } else if (library) {
                move(labels_.at(presetNameId),x,toolY+5,73,21);
                move(at(presetNameId),x+76,toolY,138,26);
                move(at(savePresetId),x+220,toolY,122,27);
                move(at(duplicateId),x+350,toolY,109,27,item() && !item()->preset.empty());
            } else if (parameters) {
                layoutEditor(x,toolY,width);
            } else {
                move(at(pauseId),x,toolY+10,140,29);
                move(labels_.at(sliderId),x+150,toolY+15,42,21);
                move(at(sliderId),x+195,toolY+10,101,28);
                move(at(speedId),x+303,toolY+11,58,26);
                move(labels_.at(speedId),x+369,toolY+15,19,21);
                move(labels_.at(fpsId),x+409,toolY-6,93,18);
                move(at(fpsId),x+409,toolY+12,93,220);
                move(at(liveId),x,actionY+3,194,25);
            }
        }
        for (auto window : pageControls_)
            if (std::ranges::find(placed_,window)==placed_.end()) ShowWindow(window,SW_HIDE);
        updateHooks();
        InvalidateRect(hwnd_,nullptr,TRUE);
    }
    void updateHooks() {
        const bool active=showsPreview() && !IsIconic(hwnd_) && IsWindowVisible(hwnd_);
        if (active && !eventTarget) {
            eventTarget = hwnd_;
            constexpr std::array<std::pair<DWORD,DWORD>,4> ranges{{
                {EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND},
                {EVENT_SYSTEM_MINIMIZESTART,EVENT_SYSTEM_MINIMIZEEND},
                {EVENT_OBJECT_CREATE,EVENT_OBJECT_LOCATIONCHANGE},
                {EVENT_OBJECT_CLOAKED,EVENT_OBJECT_UNCLOAKED}}};
            for (size_t i=0;i<ranges.size();++i)
                hooks_[i] = SetWinEventHook(ranges[i].first,ranges[i].second,nullptr,windowEvent,0,0,
                    WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        } else if (!active && eventTarget) {
            eventTarget = nullptr;
            for (auto& hook : hooks_) if (hook) UnhookWinEvent(std::exchange(hook,nullptr));
        }
    }
    void refresh(bool coverage=false) noexcept {
        if (!preview_) return;
        try {
            preview_->update(coverage);
            prepareThumbnail();
            updateSceneReadout();
        }
#ifdef PAPER_PORTABLE
        catch (const GraphicsInitializationError&) { try { status(graphicsHelp); } catch (...) {} }
#endif
        catch (...) { try { status(L"Vorschau nicht verfügbar · "+errorText()); } catch (...) {} }
    }
    void libraryJob(std::function<std::wstring()> job = {},bool reload = true) {
        if (libraryBusy_) return;
        libraryBusy_ = true;
        libraryWorker_ = std::jthread([this,job=std::move(job),reload] {
            LibraryResult result{{},{},{},{},reload};
            try {
                winrt::init_apartment(winrt::apartment_type::multi_threaded);
                struct Scope { ~Scope() { winrt::uninit_apartment(); } } scope;
                if (job) result.selected = job();
                if (reload) {
                    result.items = manager::library();
                    result.profiles = control::profiles();
                }
            } catch (...) { result.error = errorText(); }
            {
                std::lock_guard lock(libraryMutex_);
                libraryResult_ = std::move(result);
            }
            PostMessageW(hwnd_,libraryMessage,0,0);
        });
    }
    std::filesystem::path thumbnailPath(const Item& item) const {
        if (item.id==L"builtin.vortex" || item.id==L"builtin.solar_explorer")
            return thumbnailFile(key(item),PAPER_VERSION_W+item.changes,dpi_);
        return thumbnailFile(key(item),item.changes,dpi_);
    }
    void prepareThumbnail() {
        if (!thumbnailPending_ || dirty_ || libraryBusy_ || !item() || !item()->available ||
            !preview_->hasFrame() || !preview_->visible()) return;
        thumbnailPending_ = false;
        const auto file = thumbnailPath(*item());
        if (control::isPlainFile(file)) return;
        auto bitmap = std::shared_ptr<std::remove_pointer_t<HBITMAP>>(
            captureThumbnail(preview_->window(),dip(42),dip(24)), [](HBITMAP value) { if (value) DeleteObject(value); });
        if (!bitmap) return;
        libraryJob([file,bitmap=std::move(bitmap)] {
            try { saveThumbnail(file,bitmap.get()); } catch (...) {}
            return std::wstring{};
        },false);
    }
    int listImage(int row) {
        if (!thumbnails_ || !preview_ || !preview_->visible() || row<0 || size_t(row)>=visible_.size())
            return I_IMAGENONE;
        const auto& item = items_.at(visible_.at(row));
        const auto id = std::wstring(key(item));
        if (auto found = thumbnailIndices_.find(id); found!=thumbnailIndices_.end()) return found->second;
        const auto maxImages = std::min(256,8*1024*1024/(std::max(1,dip(42)*dip(24))*4));
        if (ImageList_GetImageCount(thumbnails_)>=maxImages) return I_IMAGENONE;
        int image = I_IMAGENONE;
        if (auto bitmap=readThumbnail(thumbnailPath(item),dip(42),dip(24))) {
            image = ImageList_Add(thumbnails_,bitmap,nullptr);
            DeleteObject(bitmap);
        }
        thumbnailIndices_[id] = image;
        return image;
    }
    void listItems(std::wstring_view prefer) {
        const std::wstring wanted(prefer);
        suppressed_ = true;
        ListView_DeleteAllItems(list_);
        visible_.clear();
        for (size_t i=0;i<items_.size();++i)
            if (!checked(onlyFavoritesId) || items_[i].favorite) visible_.push_back(i);
        if (choice(sortId)==1) std::stable_sort(visible_.begin(),visible_.end(),[this](size_t a,size_t b) {
            return items_[a].kind<items_[b].kind;
        });
        int preferred = -1, row = 0;
        for (const auto i : visible_) {
            const auto& item = items_[i];
            auto name = item.name+(item.favorite ? L"  ★" : L"")+(item.available ? L"" : L"  (fehlt)");
            LVITEMW entry{};
            entry.mask = LVIF_TEXT | LVIF_IMAGE;
            entry.iItem = row;
            entry.pszText = name.data();
            entry.iImage = I_IMAGECALLBACK;
            ListView_InsertItem(list_,&entry);
            if (key(item)==wanted) preferred = row;
            ++row;
        }
        fitLibraryColumn();
        if (preferred<0 && row) preferred = 0;
        if (preferred>=0) ListView_SetItemState(list_,preferred,LVIS_SELECTED | LVIS_FOCUSED,LVIS_SELECTED | LVIS_FOCUSED);
        suppressed_ = false;
        selectRow(preferred);
    }
    const ParamField* selectedParameter() const {
        const int index = choice(parameterId);
        return editor_ && index>=0 && size_t(index)<editor_->fields.size() ? &editor_->fields[index] : nullptr;
    }
    void syncParameter() {
        const auto* field = selectedParameter();
        if (!field) return;
        const auto& value = parameterText_.at(size_t(choice(parameterId)));
        const auto wasSuppressed = std::exchange(suppressed_,true);
        caption(at(valueId),value);
        SendMessageW(at(valueChoiceId),CB_RESETCONTENT,0,0);
        for (auto option : field->choices)
            SendMessageW(at(valueChoiceId),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(option.data()));
        if (!field->choices.empty()) choose(valueChoiceId,std::stoi(value));
        if (std::holds_alternative<bool GeneratorParams::*>(field->member)) check(valueCheckId,value==L"true");
        if (field->step>0 && field->choices.empty()) {
            const auto slider = at(valueSliderId);
            SendMessageW(slider,TBM_SETRANGEMAX,TRUE,LPARAM(std::llround((field->maximum-field->minimum)/field->step)));
            try {
                const auto v = std::clamp(decimal(value),field->minimum,field->maximum);
                SendMessageW(slider,TBM_SETPOS,TRUE,LPARAM(std::llround((v-field->minimum)/field->step)));
            } catch (const std::exception&) {}
        }
        suppressed_ = wasSuppressed;
    }
    void loadParameters(const GeneratorDesc* desc,const json::JsonObject& animation) {
        const bool changed = editor_!=desc;
        editor_ = desc;
        const auto selected = changed ? 0 : std::max(0,choice(parameterId));
        SendMessageW(at(parameterId),CB_RESETCONTENT,0,0);
        parameterText_.clear();
        if (!desc) return;
        const auto defaults = writeParameters(*desc,desc->defaults);
        for (const auto& field : desc->fields) {
            const auto name = std::wstring(field.label);
            if (field.id!=L"clockReference" && field.id!=L"satelliteRevision" && field.id!=L"focusSatellite" &&
                field.id!=L"galacticTarget" && field.id!=L"eclipseTrack" && field.id!=L"planetObservation" &&
                field.id!=L"siteView")
                SendMessageW(at(parameterId),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));
            const auto value = animation.HasKey(field.id) ? animation.GetNamedValue(field.id) : defaults.GetNamedValue(field.id);
            if (value.ValueType()==json::JsonValueType::String) parameterText_.emplace_back(value.GetString());
            else if (value.ValueType()==json::JsonValueType::Array) {
                const auto pair = value.GetArray();
                parameterText_.push_back(std::to_wstring(int(pair.GetNumberAt(0)))+L", "+std::to_wstring(int(pair.GetNumberAt(1))));
            } else parameterText_.emplace_back(value.Stringify());
        }
        if (isExplorer()) {
            const int planet=int(animation.GetNamedNumber(L"focusBody",desc->defaults.focusBody));
            const int sat=int(animation.GetNamedNumber(L"focusSatellite",0));
            selectDestination(galactic::navigationId(planet,int(animation.GetNamedNumber(L"satelliteGroup",0)),sat,int(animation.GetNamedNumber(L"galacticTarget",0))));
        }
        choose(parameterId,selected);
        syncParameter();
    }
    json::JsonObject animationChanges() const {
        json::JsonObject animation;
        if (!editor_) {
            animation.SetNamedValue(L"originCell",pair(textOf(at(originId)),INT_MIN));
            return animation;
        }
        for (size_t i=0; i<editor_->fields.size(); ++i) {
            const auto& field = editor_->fields[i];
            const auto& value = parameterText_[i];
            const auto parsed = std::visit([&](auto member) -> json::IJsonValue {
                using T = std::remove_cvref_t<decltype(editor_->defaults.*member)>;
                if constexpr (std::is_same_v<T,double>) return num(decimal(value));
                else if constexpr (std::is_same_v<T,int>) return num(double(integer(value,int64_t(field.minimum),int64_t(field.maximum))));
                else if constexpr (std::is_same_v<T,bool>) return flag(value==L"true");
                else if constexpr (std::is_same_v<T,std::wstring>) return str(value);
                else return pair(value,int(field.minimum));
            },field.member);
            animation.SetNamedValue(field.id,parsed);
        }
        readParameters(*editor_,animation);
        return animation;
    }
    void pickColor(int id) {
        static std::array<COLORREF,16> custom{};
    CHOOSECOLORW dialog{};
    dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = hwnd_;
        dialog.lpCustColors = custom.data();
        dialog.Flags = CC_FULLOPEN | CC_RGBINIT;
        const auto text = textOf(at(id));
        if (text.size()==7 && text[0]==L'#' && text.find_first_not_of(L"0123456789abcdefABCDEF",1)==text.npos) {
            const auto hex = std::stoul(text.substr(1),nullptr,16);
            dialog.rgbResult = RGB((hex>>16)&255,(hex>>8)&255,hex&255);
        }
        if (ChooseColorW(&dialog)) {
            wchar_t value[8]{};
            swprintf_s(value,L"#%02X%02X%02X",unsigned(GetRValue(dialog.rgbResult)),
                unsigned(GetGValue(dialog.rgbResult)),unsigned(GetBValue(dialog.rgbResult)));
            caption(at(id),value);
        }
    }
    void loadControls(bool useActive) {
        if (!item() || !item()->available) return;
        const auto& selected = *item();
        const auto* descriptor = generator(selected.id);
        sourceType_ = descriptor ? descriptor->id : L"clip";
        json::JsonObject config;
        if (!selected.changes.empty()) config = json::JsonObject::Parse(selected.changes);
        else if (useActive && connected_ && state_.GetNamedString(L"wallpaperId",L"")==selected.id)
            config = state_.GetNamedObject(L"config");
        const auto animation = config.GetNamedObject(L"animation",json::JsonObject{});
        if (descriptor && descriptor->type==SourceType::solarExplorer && !animation.HasKey(L"epochDay") &&
            !animation.HasKey(L"realTime") && !selected.preset.empty()) {
            if (std::holds_alternative<SolarExplorer>(preview_->source())) {
                const auto& current=preview_->spec().params;
                animation.SetNamedValue(L"epochDay",num(preview_->solarDay()));
                animation.SetNamedValue(L"realTime",flag(current.realTime));
                animation.SetNamedValue(L"daysPerSecond",num(current.daysPerSecond));
                animation.SetNamedValue(L"clockReference",num(astro::nowDay()));
            } else animation.SetNamedValue(L"realTime",flag(true));
        }
        if (descriptor && descriptor->type==SourceType::solarExplorer && !selected.preset.empty() &&
            animation.GetNamedNumber(L"clockReference",-1)==0)
            animation.SetNamedValue(L"clockReference",num(astro::nowDay()));
        const auto playback = config.GetNamedObject(L"playback",json::JsonObject{});
        const auto colors = config.GetNamedObject(L"palette",json::JsonObject{});
        const auto speed = exactInt(playback.GetNamedNumber(L"speedPermille",1000),1,PlaybackTime::maxSpeed);
        suppressed_ = true;
        loadParameters(descriptor,animation);
        caption(at(speedId),std::to_wstring(speed));
        SendMessageW(at(sliderId),TBM_SETPOS,TRUE,LPARAM(std::clamp<int64_t>(speed,250,3000)));
        caption(at(originId),pairText(animation,L"originCell",0,0));
        caption(at(fgId),colors.GetNamedString(L"foreground",L"#6CE8BD"));
        caption(at(bgId),colors.GetNamedString(L"background",L"#09131B"));
        const auto fps = connected_ && state_.GetNamedBoolean(L"fpsLocked")
            ? state_.GetNamedNumber(L"fps") : config.GetNamedNumber(L"fps",30);
        caption(at(fpsId),std::to_wstring(exactInt(fps,1,maxFps)));
        check(loopId,playback.GetNamedBoolean(L"loop",true));
        suppressed_ = false;
        layout();
    }
    void selectRow(int row) {
        if (row<0 || size_t(row)>=visible_.size()) {
            chosen_.reset();
            preview_->suspend(true);
            refresh();
            updateState();
            return;
        }
        const auto index = visible_.at(row);
        const auto wanted = key(items_.at(index));
        const bool same = wanted==selectedKey_;
        if (!same) {
            pendingLive_ = false;
            KillTimer(hwnd_,desktopTimer);
        }
        chosen_ = index;
        selectedKey_ = wanted;
        caption(heading_,item()->name);
        caption(detail_,item()->kind+L"  ·  "+item()->description);
        caption(at(favoriteId),item()->favorite ? L"Entfernen ★" : L"Favorit ★");
        if (!same || !dirty_) {
            activateWhenConnected_ = false;
            dirty_ = false;
            check(liveId,false);
            base_ = state_;
            loadControls(true);
            schedulePreview();
            thumbnailPending_ = true;
        }
        updateState();
    }
    json::JsonObject changes() const {
        json::JsonObject values, playback, colors;
        playback.SetNamedValue(L"speedPermille",num(double(integer(textOf(at(speedId)),1,PlaybackTime::maxSpeed))));
        const auto color = [this](int id) {
            auto value = textOf(at(id));
            if (value.size()!=7 || value[0]!=L'#' || value.find_first_not_of(L"0123456789abcdefABCDEF",1)!=value.npos)
                throw std::invalid_argument("Farbe als #RRGGBB eingeben");
            return str(value);
        };
        colors.SetNamedValue(L"foreground",color(fgId));
        colors.SetNamedValue(L"background",color(bgId));
        if (!editor_) playback.SetNamedValue(L"loop",flag(checked(loopId)));
        values.SetNamedValue(L"animation",animationChanges());
        values.SetNamedValue(L"palette",colors);
        values.SetNamedValue(L"playback",playback);
        if (!connected_ || !state_.GetNamedBoolean(L"fpsLocked")) {
            const auto rate = integer(textOf(at(fpsId)),1,maxFps);
            values.SetNamedValue(L"fps",num(double(rate)));
        }
        return values;
    }
    void schedulePreview(UINT delay = 130) {
        KillTimer(hwnd_,editTimer);
        ++loadId_;
        fastPreviewRequested_ = false;
        if (!item() || !item()->available) {
            preview_->suspend(true);
            if (item()) status(L"Fehlendes oder ungültiges Wallpaper");
            refresh();
            return;
        }
        if (delay==1) {
            fastPreviewRequested_ = true;
            if (!fastPreviewPosted_)
                fastPreviewPosted_ = PostMessageW(hwnd_,fastPreviewMessage,0,0)!=FALSE;
            if (fastPreviewPosted_) return;
        }
        SetTimer(hwnd_,editTimer,delay,nullptr);
    }
    void loadPreview(bool immediate = false) {
        KillTimer(hwnd_,editTimer);
        if (!item() || !item()->available) return;
        try {
            const auto patch = changes();
            const auto id = item()->id;
            if (immediate && editor_ && preview_->spec().type==editor_->type) {
                auto next = preview_->spec();
                next.params = readParameters(*editor_,patch.GetNamedObject(L"animation"));
                next.origin = next.params.origin;
                next.size = next.params.size;
                if (canUpdateSource(preview_->spec(),next)) {
                    const auto config = control::itemConfig(id);
                    control::mergeSettings(config,patch);
                    control::versionAnimation(config);
                    auto settings = previewSettings_;
                    settings.configJson = config.Stringify();
                    preview_->select(loadSelection(settings,&preview_->spec(),{},preview_->residentBytes()));
                    preview_->suspend(locked_);
                    valid_ = true;
                    refresh();
                    updateState();
                    return;
                }
            }
            const auto data = std::wstring(patch.Stringify());
            loader_->request(loadId_,preview_->spec(),preview_->source(),preview_->residentBytes(),[id,data] {
                const auto config = control::itemConfig(id);
                control::mergeSettings(config,json::JsonObject::Parse(data));
                control::versionAnimation(config);
                return std::wstring(config.Stringify());
            });
        } catch (...) {
            valid_ = false;
            status(L"Vorschau abgelehnt · "+errorText());
            updateState();
        }
    }
    void edited(bool desktop=true,UINT delay=130) {
        if (suppressed_) return;
        if (!dirty_) base_ = state_;
        dirty_ = true;
        valid_ = true;
        ++editId_;
        status(L"Ungespeicherte Änderungen · Vorschau");
        schedulePreview(delay);
        if (desktop && checked(liveId)) SetTimer(hwnd_,desktopTimer,250,nullptr);
        updateState();
    }
    void updateState() {
        nextReadout_=Time{};
        if (isExplorer() && preview_->spec().type==SourceType::solarExplorer) {
            const auto& p=preview_->spec().params;
            auto scene=std::get_if<SolarExplorer>(&preview_->source());
            const int id=galactic::navigationId(p.focusBody,p.satelliteGroup,p.focusSatellite,p.galacticTarget);
            if(scene) caption(focusLabel_,winrt::to_hstring(scene->objectName(id)));
        } else caption(focusLabel_,L"");
        const auto* selected = item();
        const bool available = selected && selected->available;
        const bool running = connected_ && state_.GetNamedString(L"mode")!=L"diagnostic";
        const bool active = available && running && state_.GetNamedString(L"wallpaperId",L"")==selected->id;
        caption(at(applyId),active ? L"Übernehmen" : L"Aktivieren");
        EnableWindow(at(applyId),available && valid_ && inFlight_.empty());
        EnableWindow(at(liveId),active);
        if (!active) check(liveId,false);
        EnableWindow(at(fpsId),!connected_ || !state_.GetNamedBoolean(L"fpsLocked"));
        EnableWindow(at(savePresetId),available && valid_);
        EnableWindow(at(favoriteId),selected!=nullptr);
        EnableWindow(at(connectId),!connected_);
        EnableWindow(at(exitId),connected_);
        EnableWindow(at(desktopPauseId),connected_);
        EnableWindow(at(profileApplyId),running && choice(profileId)>0 && inFlight_.empty());
        if (connected_) {
            const bool manual = state_.GetNamedBoolean(L"manualPaused");
            caption(at(desktopPauseId),manual ? L"Desktop fortsetzen" : L"Desktop pausieren");
            auto name = std::wstring(state_.GetNamedString(L"name",L""));
            const auto paused = manual ? L"Manuell pausiert" : state_.GetNamedBoolean(L"locked") ? L"Windows-Sitzung gesperrt" :
                state_.GetNamedBoolean(L"paused") ? L"Automatisch pausiert" : L"Wiedergabe läuft";
            std::wstring interaction;
            if (state_.GetNamedBoolean(L"desktopInteraction",false)) interaction=L"\r\nDesktop-Interaktion aktiv";
            else if (state_.HasKey(L"desktopHotkeyRegistered") && !state_.GetNamedBoolean(L"desktopHotkeyRegistered"))
                interaction=L"\r\nInteraktion über das Tray · Tastenkombination nicht verfügbar";
            caption(generalText_,L"Aktuell · "+name+L"\r\n"+paused+L"\r\n"+
                std::to_wstring(int(state_.GetNamedNumber(L"fps")))+L" FPS"+
                (state_.GetNamedBoolean(L"fpsLocked") ? L" (Startvorgabe)" : L"")+
                (state_.GetNamedBoolean(L"sessionOnly") ? L" · Änderungen gelten für diese Sitzung" : L"")+interaction);
        } else caption(generalText_,L"Wallpaper-Runtime nicht verbunden. Die Bibliothek und Vorschau sind verfügbar.");
        updateSceneReadout();
    }
    void apply(bool profile=false) {
        KillTimer(hwnd_,desktopTimer);
        if (!inFlight_.empty()) {
            if (!profile && checked(liveId)) pendingLive_ = true;
            return;
        }
        if (!connected_) {
            activateWhenConnected_ = true;
            if (FindWindowW(L"PaperEngine.Spanning.Controller",nullptr)) {
                connection_->reconnect();
                status(L"Vorhandene Runtime wird geprüft …");
            } else if (!connection_->starting()) {
                activateWhenConnected_ = false;
                status(L"Die Wallpaper-Runtime konnte nicht gestartet werden.");
            } else status(L"Runtime startet …");
            return;
        }
        if (!profile && (!item() || !item()->available)) return;
        auto anchor = !profile && base_ ? base_ : state_;
        const auto id = profile ? state_.GetNamedString(L"wallpaperId",L"") : winrt::hstring(item()->id);
        if (id.empty()) {
            status(L"Dieses externe Wallpaper besitzt keine Bibliotheks-ID.");
            return;
        }
        if (!profile && id==L"builtin.solar_explorer" && !state_.GetNamedBoolean(L"astronomicalTimeV1",false)) {
            status(L"Die astronomische Desktop-Szene benötigt die Runtime ab 0.8.0. Die lokale Vorschau ist verfügbar.");
            return;
        }

        if (!profile && id==L"builtin.planet" && !state_.GetNamedBoolean(L"planetV1",false)) {
            status(L"Für den Desktop-Planeten wird PaperEngine 0.5.0 benötigt. Die lokale Vorschau ist verfügbar.");
            return;
        }
        auto request = control::message(L"ApplySelection",control::uuid());
        const bool procedural = state_.GetNamedBoolean(L"generatorParameters",false);
        if (procedural) request.SetNamedValue(L"generatorParameters",flag(true));
        request.SetNamedValue(L"instanceId",anchor.GetNamedValue(L"instanceId"));
        request.SetNamedValue(L"baseRevision",anchor.GetNamedValue(L"configRevision"));
        request.SetNamedValue(L"baseStoreRevision",anchor.GetNamedValue(L"storeRevision"));
        request.SetNamedValue(L"wallpaperId",str(id));
        request.SetNamedValue(L"name",profile ? state_.GetNamedValue(L"name") : str(item()->name));
        if (profile) {
            const auto selection = choice(profileId);
            if (selection<1 || size_t(selection)>profiles_.size()) return;
            request.SetNamedValue(L"profileId",str(profiles_.at(selection-1).first));
        }
        else {
            auto draft = changes();
            if (isExplorer() && valid_) {
                if (const auto* s=std::get_if<SolarExplorer>(&preview_->source());
                    s && preview_->spec().params.epochDay==draft.GetNamedObject(L"animation").GetNamedNumber(L"epochDay")) {
                    const auto animation=draft.GetNamedObject(L"animation");
                    const auto& settings=preview_->spec().params;
                    if (!settings.realTime && settings.clockReference==0)
                        animation.SetNamedValue(L"epochDay",num(preview_->solarDay()));
                }
            }
            if (!procedural && editor_) {
                const auto animation = draft.GetNamedObject(L"animation");
                const auto defaults = writeParameters(*editor_,editor_->defaults);
                if (editor_->type!=SourceType::wave && editor_->type!=SourceType::torus) {
                    status(L"Für dieses Wallpaper wird PaperEngine 0.4.0 benötigt.");
                    return;
                }
                for (const auto& field : editor_->fields) {
                    if (field.legacy) continue;
                    if (animation.GetNamedValue(field.id).Stringify()!=defaults.GetNamedValue(field.id).Stringify()) {
                        status(L"Für diese Parameter wird PaperEngine 0.4.0 benötigt.");
                        return;
                    }
                    animation.Remove(field.id);
                }
            }
            request.SetNamedValue(L"changes",draft);
            if (isExplorer()) {
                if (state_.GetNamedBoolean(L"observerSiteV1",false)) {
                    json::JsonObject observer;
                    if (const auto site=effectiveSite()) {
                        observer.SetNamedValue(L"latitude",num(site->latitude));
                        observer.SetNamedValue(L"longitude",num(site->longitude));
                    }
                    request.SetNamedValue(L"observer",observer);
                } else {
                    const auto animation=draft.GetNamedObject(L"animation");
                    if (animation.GetNamedNumber(L"siteView",0)!=0. || effectiveSite()) {
                        status(L"Standortansichten auf dem Desktop benötigen PaperEngine 0.9.2.3.");
                        return;
                    }
                    animation.Remove(L"siteView");
                }
            }
            if (!item()->preset.empty()) request.SetNamedValue(L"presetId",str(item()->preset));
        }
        if (!connection_->send(request)) return;
        sentEdit_ = editId_;
        inFlight_ = request.GetNamedString(L"requestId");
        status(L"Desktop-Änderung wird gesendet …");
        updateState();
    }
    void acceptState(const json::JsonObject& next) {
        if (next.GetNamedString(L"type")==L"Stopping") {
            stopping_ = true;
            PostMessageW(hwnd_,WM_CLOSE,0,0);
            return;
        }
        if (!next.HasKey(L"instanceId")) return;
        if (connected_ && state_.GetNamedString(L"instanceId")==next.GetNamedString(L"instanceId") &&
            state_.GetNamedNumber(L"stateSeq")>next.GetNamedNumber(L"stateSeq")) return;
        const bool wasConnected = connected_;
        const bool wasInteracting=wasConnected && state_.GetNamedBoolean(L"desktopInteraction",false);
        state_ = next;
        connected_ = true;
        if (!dirty_) base_ = state_;
        if (!wasConnected) {
            status(L"Desktop verbunden · "+std::wstring(state_.GetNamedString(L"name",L"")));
            if (!dirty_ && item()) {
                if (state_.GetNamedNumber(L"cameraRevision",0)>0) listItems(L"builtin.solar_explorer");
                else { loadControls(true); schedulePreview(); }
            }
            if (std::exchange(activateWhenConnected_,false)) {
                base_ = state_;
                apply();
            }
        }
        if (wasInteracting && !state_.GetNamedBoolean(L"desktopInteraction",false) &&
            !dirty_ && item() && key(*item())==L"builtin.solar_explorer") {
            loadControls(true);
            schedulePreview();
        }
        if (!inFlight_.empty() && state_.GetNamedString(L"lastRequestId",L"")==inFlight_) {
            if (sentEdit_==editId_) dirty_ = false;
            base_ = state_;
        }
        if (!unconfirmed_.empty() && state_.GetNamedString(L"lastRequestId",L"")==unconfirmed_) {
            if (sentEdit_==editId_) dirty_ = false;
            base_ = state_;
            unconfirmed_.clear();
            status(L"Aktiv · "+std::wstring(state_.GetNamedString(L"name",L"")));
        }
        updateState();
    }
    void connectionUpdates() {
        for (const auto& update : connection_->take()) {
            using Kind=Connection::Update::Kind;
            if (update.kind==Kind::topology) {
                views_ = json::JsonArray::Parse(update.text);
                updateMap();
            } else if (update.kind==Kind::state) {
                if (update.text.empty()) {
                    connected_ = false;
                    views_.Clear();
                    updateMap();
                    status(FindWindowW(L"PaperEngine.Spanning.Controller",nullptr) ?
                        L"Runtime ohne kompatiblen Steuerkanal · lokale Vorschau verfügbar" :
                        L"Runtime offline · lokale Vorschau verfügbar");
                    updateState();
                } else acceptState(json::JsonObject::Parse(update.text));
            } else if (update.kind==Kind::queued) status(L"Eingereiht · Runtime prüft die Auswahl …");
            else if (update.kind==Kind::error) {
                pendingLive_ = false;
                unconfirmed_ = std::exchange(inFlight_,{});
                status(L"Übernahme unklar · "+update.text);
                if (connected_) acceptState(state_);
                connection_->reconnect();
                updateState();
            } else {
                const auto result = json::JsonObject::Parse(update.text);
                const auto type = result.GetNamedString(L"type");
                if (type==L"Applied") {
                    if (!inFlight_.empty() && sentEdit_==editId_) dirty_ = false;
                    acceptState(result);
                    base_ = state_;
                    status(L"Aktiv · "+std::wstring(result.GetNamedString(L"name",L"")));
                } else if (type==L"Conflict")
                    status(L"Zwischenzeitlich geändert · Zurücksetzen lädt den aktuellen Stand");
                else if (type==L"Rejected")
                    status(L"Abgelehnt · "+std::wstring(result.GetNamedString(L"detail",L"Ungültige Auswahl")));
                else if (type==L"Stopping") acceptState(result);
                inFlight_.clear();
                updateState();
                if (std::exchange(pendingLive_,false) && type==L"Applied" && checked(liveId) && dirty_)
                    apply();
            }
        }
    }
    void updateMap() {
        std::wstring description;
        std::optional<WorldBox> total, first;
        if (connected_) {
            description = L"Spanning · "+std::wstring(state_.GetNamedString(L"profileId",L""))+L"\r\n";
            unsigned index = 0;
            for (uint32_t i=0;i<views_.Size();++i) {
                const auto view = views_.GetObjectAt(i);
                const auto world = view.GetNamedArray(L"world");
                const WorldBox box{{world.GetNumberAt(0),world.GetNumberAt(1)},
                                   {world.GetNumberAt(2),world.GetNumberAt(3)}};
                if (total) total->include(box); else total = first = box;
                const auto r = view.GetNamedArray(L"desktop");
                const auto targets = view.GetNamedArray(L"targets");
                ++index;
                for (uint32_t j=0;j<targets.Size();++j) {
                    const auto target = targets.GetObjectAt(j);
                    const int preferredWidth = int(target.GetNamedNumber(L"preferredWidth",0));
                    const int preferredHeight = int(target.GetNamedNumber(L"preferredHeight",0));
                    description += std::to_wstring(index)+L"   "+std::wstring(target.GetNamedString(L"name"))+L"   "+
                        std::to_wstring(int(r.GetNumberAt(2)-r.GetNumberAt(0)))+L" × "+
                        std::to_wstring(int(r.GetNumberAt(3)-r.GetNumberAt(1)))+L"   "+
                        std::to_wstring(int(view.GetNamedNumber(L"dpi")*100/96))+L" %   "+
                        (int(target.GetNamedNumber(L"rotation"))%2==0 ? L"Hochformat" : L"Querformat");
                    if (preferredWidth && preferredHeight)
                        description += L"   ·   Bevorzugter Modus "+std::to_wstring(preferredWidth)+L" × "+std::to_wstring(preferredHeight);
                    description += L"\r\n";
                }
            }
        } else description = L"Die Runtime ist offline.";
        preview_->world(total,first);
        refresh();
        caption(mapText_,description);
        InvalidateRect(hwnd_,&mapArea_,TRUE);
    }
    void paintMap(HDC dc) {
        if (page_!=Page::monitors || !views_.Size()) return;
        std::vector<WorldBox> boxes;
        for (uint32_t i=0;i<views_.Size();++i) {
            auto r = views_.GetObjectAt(i).GetNamedArray(choice(mapModeId)==1 ? L"desktop" : L"world");
            boxes.push_back({{r.GetNumberAt(0),r.GetNumberAt(1)},{r.GetNumberAt(2),r.GetNumberAt(3)}});
        }
        auto total = boxes.front();
        for (auto box : boxes) total.include(box);
        const auto size = total.mapPoint(total.last);
        const auto scale = std::min((mapArea_.right-mapArea_.left-6)/size.x,(mapArea_.bottom-mapArea_.top-6)/size.y);
        const double x = mapArea_.left+((mapArea_.right-mapArea_.left)-size.x*scale)/2;
        const double y = mapArea_.top+((mapArea_.bottom-mapArea_.top)-size.y*scale)/2;
        for (size_t i=0;i<boxes.size();++i) {
            const auto a = total.mapPoint(boxes[i].first), b = total.mapPoint(boxes[i].last);
            RECT r{LONG(x+a.x*scale),LONG(y+a.y*scale),LONG(x+b.x*scale),LONG(y+b.y*scale)};
            FillRect(dc,&r,dark_ ? surface_ : GetSysColorBrush(COLOR_BTNFACE));
            FrameRect(dc,&r,GetSysColorBrush(dark_ ? COLOR_GRAYTEXT : COLOR_WINDOWTEXT));
            SetBkMode(dc,TRANSPARENT);
            SetTextColor(dc,dark_ ? foreground : GetSysColor(COLOR_WINDOWTEXT));
            const auto name = std::to_wstring(i+1);
            DrawTextW(dc,name.c_str(),-1,&r,DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }
    void paintChrome(HDC dc,RECT r) const {
        const auto footer=r.bottom-dip(34);
        fill(dc,{0,0,dip(sidebarWidth),footer},rail);
        fill(dc,{dip(sidebarWidth-1),0,dip(sidebarWidth-1)+1,footer},line);
        fill(dc,{0,footer,r.right,r.bottom},chrome);
        fill(dc,{0,footer,r.right,footer+1},line);
        if (!showsPreview()) return;
        fill(dc,stageArea_,line);
        auto stage=stageArea_;
        InflateRect(&stage,-1,-1);
        fill(dc,stage,canvas);
        if (!IsRectEmpty(&infoArea_)) {
            fill(dc,infoArea_,line);
            auto area=infoArea_;
            InflateRect(&area,-1,-1);
            fill(dc,area,surface);
            fill(dc,{area.left+dip(14),area.top+dip(75),area.right-dip(14),area.top+dip(75)+1},line);
            fill(dc,{area.left+dip(14),area.top+dip(195),area.right-dip(14),area.top+dip(195)+1},line);
        }
    }
    LRESULT drawButton(const DRAWITEMSTRUCT& item) {
        const auto id = item.CtlID;
        const auto nav=std::ranges::find_if(navigation,[id](const auto& entry) { return UINT(entry.first)==id; });
        const bool tab=nav!=navigation.end();
        const bool selected=tab && (nav->second==page_ || (id==generalId && page_==Page::monitors));
        const bool enabled = !(item.itemState & ODS_DISABLED);
        const bool down = (item.itemState & ODS_SELECTED)!=0;
        const bool hot = enabled && item.hwndItem==hotButton_;
        const bool primary = enabled && (id==applyId || id==IDC_SET_DATE);
        RECT text = item.rcItem;
        COLORREF ink{};
        if (dark_) {
            if (!tab) {
                fill(item.hDC,text,primary ? accent : line);
                InflateRect(&text,-1,-1);
            }
            const auto bed=tab ? selected ? hover : rail : surface;
            fill(item.hDC,text,primary && !down ? (hot ? foreground : accent) : down ? pressed : hot ? hover : bed);
            if (selected) fill(item.hDC,{text.left,text.top,text.left+dip(2),text.bottom},accent);
            ink=!enabled ? secondary : primary && !down ? canvas : selected ? accent : foreground;
        } else {
            fill(item.hDC,text,GetSysColor(down || selected ? COLOR_HIGHLIGHT : COLOR_BTNFACE));
            ink=GetSysColor(!enabled ? COLOR_GRAYTEXT : down || selected ? COLOR_HIGHLIGHTTEXT : COLOR_BTNTEXT);
        }
        SetBkMode(item.hDC,TRANSPARENT);
        SetTextColor(item.hDC,ink);
        if (tab) text.left+=dip(9);
        DrawTextW(item.hDC,textOf(item.hwndItem).c_str(),-1,&text,
                  (tab ? DT_LEFT : DT_CENTER) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS |
                  (item.itemState & ODS_NOACCEL ? DT_HIDEPREFIX : 0));
        if ((item.itemState & (ODS_FOCUS | ODS_NOFOCUSRECT))==ODS_FOCUS) {
            InflateRect(&text,-3,-3);
            DrawFocusRect(item.hDC,&text);
        }
        return TRUE;
    }
    LRESULT drawCombo(const DRAWITEMSTRUCT& item) {
        const bool selected=(item.itemState & ODS_SELECTED)!=0;
        const bool disabled=(item.itemState & ODS_DISABLED)!=0;
        const auto color=dark_ ? (selected ? pressed : surface) : GetSysColor(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW);
        fill(item.hDC,item.rcItem,color);
        if (item.itemID!=UINT(-1)) {
            const auto length=SendMessageW(item.hwndItem,CB_GETLBTEXTLEN,item.itemID,0);
            if (length==CB_ERR) return TRUE;
            std::wstring label(size_t(length)+1,L'\0');
            SendMessageW(item.hwndItem,CB_GETLBTEXT,item.itemID,reinterpret_cast<LPARAM>(label.data()));
            RECT area=item.rcItem;
            area.left+=dip(4);
            SetBkMode(item.hDC,TRANSPARENT);
            SetTextColor(item.hDC,dark_ ? (disabled ? secondary : foreground) :
                GetSysColor(disabled ? COLOR_GRAYTEXT : selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
            DrawTextW(item.hDC,label.c_str(),-1,&area,DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
        if ((item.itemState & (ODS_FOCUS | ODS_NOFOCUSRECT))==ODS_FOCUS) DrawFocusRect(item.hDC,&item.rcItem);
        return TRUE;
    }
    LRESULT drawLibrary(const NMLVCUSTOMDRAW& item) {
        if (!dark_) return CDRF_DODEFAULT;
        if (item.nmcd.dwDrawStage==CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        if (item.nmcd.dwDrawStage!=CDDS_ITEMPREPAINT) return CDRF_DODEFAULT;
        const auto index=int(item.nmcd.dwItemSpec);
        const auto state=ListView_GetItemState(list_,index,LVIS_SELECTED | LVIS_FOCUSED);
        if (!(state & LVIS_SELECTED)) return CDRF_DODEFAULT;
        RECT row{}, icon{}, label{};
        if (!ListView_GetItemRect(list_,index,&row,LVIR_BOUNDS) || !ListView_GetItemRect(list_,index,&icon,LVIR_ICON) ||
            !ListView_GetItemRect(list_,index,&label,LVIR_LABEL)) return CDRF_DODEFAULT;
        fill(item.nmcd.hdc,row,hover);
        fill(item.nmcd.hdc,{row.left,row.top,row.left+dip(2),row.bottom},accent);
        if (const auto image=listImage(index); image>=0)
            ImageList_Draw(thumbnails_,image,item.nmcd.hdc,icon.left,icon.top,ILD_NORMAL);
        wchar_t title[256]{};
        ListView_GetItemText(list_,index,0,title,int(std::size(title)));
        label.right=row.right-dip(5);
        SetBkMode(item.nmcd.hdc,TRANSPARENT);
        SetTextColor(item.nmcd.hdc,foreground);
        DrawTextW(item.nmcd.hdc,title,-1,&label,DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        if ((state & LVIS_FOCUSED) && GetFocus()==list_) DrawFocusRect(item.nmcd.hdc,&row);
        return CDRF_SKIPDEFAULT;
    }
    LRESULT drawCheckbox(const NMCUSTOMDRAW& item) {
        if (!dark_ || item.dwDrawStage!=CDDS_PREPAINT) return CDRF_DODEFAULT;
        const auto window = item.hdr.hwndFrom;
        RECT checkArea{item.rc.left+dip(1),item.rc.top+(item.rc.bottom-item.rc.top-dip(15))/2,
                       item.rc.left+dip(16),item.rc.top+(item.rc.bottom-item.rc.top+dip(15))/2};
        fill(item.hdc,item.rc,background);
        const bool enabled=IsWindowEnabled(window)!=FALSE;
        const bool active=SendMessageW(window,BM_GETCHECK,0,0)==BST_CHECKED;
        fill(item.hdc,checkArea,active && enabled ? accent : secondary);
        InflateRect(&checkArea,-1,-1);
        fill(item.hdc,checkArea,active && enabled ? accent : surface);
        if (active) {
            const auto prior=SelectObject(item.hdc,GetStockObject(DC_PEN));
            const auto priorColor=SetDCPenColor(item.hdc,enabled ? canvas : secondary);
            MoveToEx(item.hdc,checkArea.left+dip(2),checkArea.top+dip(6),nullptr);
            LineTo(item.hdc,checkArea.left+dip(5),checkArea.top+dip(9));
            LineTo(item.hdc,checkArea.left+dip(10),checkArea.top+dip(3));
            SetDCPenColor(item.hdc,priorColor);
            SelectObject(item.hdc,prior);
        }
        RECT text = item.rc;
        text.left = checkArea.right+dip(6);
        SetBkMode(item.hdc,TRANSPARENT);
        SetTextColor(item.hdc,IsWindowEnabled(window) ? foreground : secondary);
        DrawTextW(item.hdc,textOf(window).c_str(),-1,&text,DT_SINGLELINE | DT_VCENTER | DT_LEFT);
        if (GetFocus()==window) DrawFocusRect(item.hdc,&text);
        return CDRF_SKIPDEFAULT;
    }
    bool isExplorer() const { return showsPreview() && editor_ && editor_->type==SourceType::solarExplorer; }
    void updateSceneReadout() {
        const auto now=Clock::now();
        if (now<nextReadout_) return;
        nextReadout_=now+std::chrono::milliseconds(250);
        std::wstring summary=L"Wallpaper · nicht verbunden";
        if (connected_) {
            if (state_.GetNamedString(L"mode")==L"diagnostic") summary=L"Wallpaper inaktiv";
            else summary=std::wstring(state_.GetNamedBoolean(L"paused") ? L"Wallpaper pausiert" : L"Wallpaper aktiv")+
                         L"  ·  "+std::to_wstring(int(state_.GetNamedNumber(L"fps")))+L" FPS Ziel";
        }
        if (const auto* scene=std::get_if<SolarExplorer>(&preview_->source()); isExplorer() && scene && preview_->hasFrame()) {
            const auto& p=preview_->spec().params;
            const double day=preview_->solarDay();
            const auto source=solar::orbitSource(day);
            summary+=source==solar::OrbitSource::horizons ? L"  ·  JPL" : L"  ·  Kepler";
            caption(stellarEpoch_,scene->horizon() ? L"Geometrischer Horizont" :
                scene->galaxyField() ? L"Karte: J2019.5 (fest)" : L"");
            if(p.satelliteGroup && !p.galacticTarget) {
                if(!scene->satelliteCatalog().warning.empty()) summary+=L" · Cache fehlerhaft";
                else if(scene->satelliteCatalog().entries.empty()) summary+=L" · Satellitendaten fehlen";
                else if(p.focusSatellite && !scene->trackedState()) summary+=L" · Satellit außerhalb der Ansicht oder Prognose";
                else if(!p.focusSatellite && std::ranges::all_of(scene->satelliteCatalog().entries,[day](auto& s){
                    return std::abs(day-s.elements.epoch)>14.;})) summary+=L" · Satelliten außerhalb der Prognose";
            }
            if (page_==Page::explorer && preview_->visible()) {
                const auto c=astro::civilAt(day);
                wchar_t stamp[48]{};
                swprintf_s(stamp,L"%04d-%02d-%02d  %02d:%02d:%02d  %s",c.year,c.month,c.day,
                           c.hour,c.minute,int(c.second),c.year<1960 ? L"TT" : L"UTC");
                caption(inlineInstant_,stamp);
                const bool paused=!p.realTime && p.daysPerSecond==0.;
                caption(at(inlinePauseId),paused ? L"Wiedergabe" : L"Pause");
                if (!paused) {
                    resumeTimeAction_=p.realTime ? IDC_PRESENT : p.daysPerSecond<0. ? IDC_BACKWARD : IDC_FORWARD;
                    if (shownTimeRate_!=p.daysPerSecond) {
                        const auto focused=GetFocus(), factor=at(inlineFactorId);
                        if (focused!=factor && !IsChild(factor,focused)) caption(factor,timeFactor(p));
                        shownTimeRate_=p.daysPerSecond;
                    }
                }
                auto mode=std::wstring(simulationMode(p,day));
                if (!paused) mode+=L"  ·  "+timeFactor(p)+L"×";
                caption(inlineMode_,mode);
                if (scene->horizon() && !IsRectEmpty(&infoArea_)) {
                    const auto id=p.focusBody;
                    const bool center=p.galacticTarget==galactic::galacticCenter;
                    const bool earth=id==solar::earth && !center;
                    caption(objectName_,center ? L"Galaktisches Zentrum" : winrt::to_hstring(solar::body(id).label).c_str());
                    caption(objectType_,L"Himmel von hier");
                    const auto value=center ? scene->galacticCenterHorizontal() : (*scene->horizon())[id];
                    constexpr double degrees=180./std::numbers::pi;
                    caption(objectLabels_[0],L"Höhe");
                    caption(objectValues_[0],earth ? L"—" : std::format(L"{:+.3f}°",value.altitude*degrees));
                    caption(objectLabels_[1],L"Richtung");
                    caption(objectValues_[1],earth ? L"—" : std::format(L"{:.3f}°",value.azimuth*degrees));
                    caption(objectLabels_[2],L"");
                    caption(objectValues_[2],L"");
                    caption(objectLabels_[3],L"");
                    caption(objectValues_[3],L"");
                    caption(objectPosition_,(earth ? std::wstring(L"Beobachter auf der Erde") :
                        value.altitude<0. ? L"Unter dem Horizont" : L"Über dem Horizont")+
                        L"\r\nGeometrischer Horizont\r\n0° Nord · 90° Ost");
                    caption(objectSource_,center ? L"Galaktische Referenzrichtung" :
                        astro::localSkyUsesJpl(day) ? L"JPL · ohne Refraktion" : L"Kepler · ohne Refraktion");
                } else if(p.galacticTarget && !IsRectEmpty(&infoArea_)) {
                    const auto id=p.galacticTarget;
                    const auto& obj=galactic::object(id);
                    if(id==galactic::neighborhood) caption(objectName_,L"Sternumgebung");
                    else caption(objectName_,winrt::to_hstring(obj.name));
                    caption(objectType_,winrt::to_hstring(obj.kind));
                    caption(objectLabels_[0],L"Abstand zur Sonne");
                    const auto pc=obj.centerPc.length();
                    caption(objectValues_[0],pc>=1000 ? std::format(L"≈ {:.1f} kpc",pc/1000.) :
                        id==galactic::orion ? L"≈ 414 pc" : std::format(L"{:.2f} pc",pc));
                    const bool model=galactic::modelTarget(id);
                    caption(objectLabels_[1],model || galactic::regionTarget(id) ? L"Darstellung" : obj.radiusPc ? L"Durchmesser" : L"Spektralklasse");
                    caption(objectValues_[1],model || galactic::regionTarget(id) ? L"Prozedural" :
                        obj.radiusPc>1000 ? std::format(L"≈ {:.0f} kpc",2*obj.radiusPc/1000.) :
                        obj.radiusPc ? std::format(L"≈ {:.0f} pc",2*obj.radiusPc) : std::wstring(obj.spectrum));
                    caption(objectLabels_[2],obj.referenceEpoch ? L"Referenzepoche" : L"Region");
                    caption(objectValues_[2],obj.referenceEpoch ? std::format(L"J{:g}",obj.referenceEpoch) :
                        id==galactic::m31System || id==galactic::giant ? L"Andromeda" :
                        id>=galactic::proxima || id<=galactic::inside ? L"Milchstraße" : L"Lokale Gruppe");
                    caption(objectLabels_[3],L"Kameraabstand");
                    const auto cameraKm=std::pow(10.,p.logDistance);
                    const auto cameraPc=cameraKm/galactic::parsecKm;
                    caption(objectValues_[3],cameraPc>=1000 ? std::format(L"{:.2f} kpc",cameraPc/1000.) :
                        cameraPc>=.01 ? std::format(L"{:.2f} pc",cameraPc) :
                        cameraKm>=galactic::auKm*.01 ? std::format(L"{:.2f} AE",cameraKm/galactic::auKm) : std::format(L"{:.0f} km",cameraKm));
                    caption(objectPosition_,model ? L"Hypothetische Darstellung\r\nModellposition und Erscheinungsbild." :
                        obj.referenceEpoch ? L"Karte · J2019.5\r\nKatalogastrometrie · ICRS" :
                        id==galactic::orion ? L"Distanz aus VLBA-Parallaxen\r\nGas und Staub stilisiert." :
                        id==galactic::galacticCenter ? L"Richtung zu Sagittarius A*\r\nSternlicht und Staub modelliert." :
                        L"Kataloganker und Strukturmodell\r\nSpiralarme und Staub rekonstruiert.");
                    caption(objectSource_,model ? L"PaperEngine · Nicht beobachtet" :
                        id>=galactic::proxima ? std::wstring(obj.source) : L"NASA · McConnachie · Strukturmodell");
                } else if(p.focusSatellite && p.satelliteGroup && p.focusBody==solar::earth && !IsRectEmpty(&infoArea_)) {
                    const auto* sat=scene->satelliteCatalog().find(p.focusSatellite);
                    caption(objectName_,winrt::to_hstring(scene->objectName(solar::count+p.focusSatellite)));
                    caption(objectType_,L"Satellit · NORAD "+std::to_wstring(p.focusSatellite));
                    caption(objectLabels_[0],L"Höhe WGS84");caption(objectLabels_[1],L"Tempo TEME");
                    caption(objectLabels_[2],L"Inklination");caption(objectLabels_[3],L"Umlaufzeit");
                    if(!sat) {
                        for(auto h:objectValues_) caption(h,L"—");
                        caption(objectPosition_,L"");caption(objectSource_,L"Keine passenden lokalen Bahndaten.");
                    }
                    if(sat) {
                        auto& e=sat->elements;
                        const double age=day-e.epoch;
                        caption(objectValues_[2],std::format(L"{:.2f}°",e.inclination));
                        caption(objectValues_[3],std::format(L"{:.2f} min",1440./e.motion));
                        const auto family=sat::feeds()[int(e.family)].label;
                        auto info=std::wstring(family)+L" · "+std::wstring(winrt::to_hstring(e.designator))+
                            L"\r\nEpoche UTC\r\n"+std::wstring(winrt::to_hstring(e.epochText.substr(0,19)))+
                            std::format(L"\r\nAbstand zur Epoche {:+.2f} d",age);
                        if(auto& state=scene->trackedState(); state && scene->satelliteAxes()) {
                            const auto& axes=*scene->satelliteAxes();
                            auto geo=sat::geographic(axes.fixed(state->km));
                            caption(objectValues_[0],std::format(L"{:.1f} km",geo.heightKm));
                            caption(objectValues_[1],std::format(L"{:.3f} km/s",state->kmPerSecond.length()));
                            info+=std::format(L"\r\n{:.2f}° {} · {:.2f}° {}",std::abs(geo.latitude),geo.latitude<0 ? L"S" : L"N",
                                std::abs(geo.longitude),geo.longitude<0 ? L"W" : L"O");
                            caption(objectSource_,std::abs(age)>3 ? L"CelesTrak · veraltete Elemente" :
                                axes.bulletin ? L"CelesTrak · SGP4 · IERS A" : L"CelesTrak · SGP4 · UT1 ≈ UTC");
                        } else {
                            caption(objectValues_[0],L"—");caption(objectValues_[1],L"—");
                            caption(objectSource_,std::abs(age)>14 ? L"Außerhalb der Prognose (±14 d)" : L"Keine Bahnlösung in dieser Ansicht");
                        }
                        caption(objectPosition_,info);
                    }
                } else if (!IsRectEmpty(&infoArea_)) {
                    caption(objectLabels_[0],L"Durchmesser");
                    const auto id=p.focusBody;
                    const auto& object=solar::body(id);
                    caption(objectName_,winrt::to_hstring(object.label));
                    caption(objectType_,id==solar::sun ? L"Stern" : id==solar::moon ? L"Natürlicher Satellit" : L"Planet");
                    const auto& frame=scene->systemFrame();
                    const auto position=frame.position[id];
                    caption(objectValues_[0],kilometres(2*object.radiusKm));
                    wchar_t rotation[32]{}, period[32]{};
                    if (const auto hours=solar::rotationPeriodHours(id)) {
                        swprintf_s(rotation,L"≈ %.2f h",*hours);
                    }
                    if (id!=solar::sun) swprintf_s(period,L"≈ %.2f d",object.periodDays);
                    caption(objectLabels_[1],*rotation ? L"Rotation" : L"");
                    caption(objectValues_[1],rotation);
                    caption(objectLabels_[2],*period ? L"Umlaufzeit" : L"");
                    caption(objectValues_[2],period);
                    caption(objectLabels_[3],id==solar::sun ? L"" : id==solar::moon ? L"Abstand zur Erde" : L"Abstand zur Sonne");
                    caption(objectValues_[3],id==solar::sun ? L"" : kilometres((position-frame.position[object.parent]).length()));
                    caption(objectPosition_,L"Heliozentrisch · Ekliptik J2000\r\nX   "+kilometres(position.x)+
                        L"\r\nY   "+kilometres(position.z)+L"\r\nZ   "+kilometres(position.y));
                    caption(objectSource_,frame.source==solar::OrbitSource::horizons ?
                        L"JPL Horizons v1 · 1972–2050" : L"Kepler-Näherung");
                }
            }
        }
        caption(sceneStatus_,summary);
    }
    std::wstring& navField(std::wstring_view key) {
        auto it=std::ranges::find(editor_->fields,key,&ParamField::id);
        return parameterText_.at(size_t(it-editor_->fields.begin()));
    }
    void setAstronomicalTime(double day,double rate,bool current,bool desktop=true) {
        auto precise=[](double v) { return std::wstring(num(v).Stringify()); };
        navField(L"epochDay")=precise(day);
        navField(L"daysPerSecond")=precise(rate);
        navField(L"realTime")=current ? L"true" : L"false";
        navField(L"clockReference")=precise(astro::nowDay());
        syncParameter();
        edited(desktop,1);
    }
    void updateTimeDialog(bool initialize) {
        if (!isExplorer() || !std::holds_alternative<SolarExplorer>(preview_->source())) {
            DestroyWindow(timeDialog_);
            return;
        }
        const auto day=preview_->solarDay();
        const auto c=astro::civilAt(day);
        const auto& p=preview_->spec().params;
        wchar_t value[144]{};
        swprintf_s(value,L"%04d-%02d-%02d  %02d:%02d:%02d  %s   ·   %s",c.year,c.month,c.day,
                   c.hour,c.minute,int(c.second),c.year<1960 ? L"TT" : L"UTC",
                   simulationMode(p,day));
        caption(GetDlgItem(timeDialog_,IDC_INSTANT),value);
        const auto source=solar::orbitSource(day);
        const wchar_t* info=L"JPL Horizons v1 · Körperzentren · 1972–2050";
        if (source==solar::OrbitSource::outsideTable) info=L"Kepler-Näherung · außerhalb der JPL-Tabelle 1972–2050";
        if (source==solar::OrbitSource::missingTable) info=L"Kepler-Näherung · horizons-v1.bin fehlt neben der Anwendung";
        if (source==solar::OrbitSource::invalidTable) info=L"Kepler-Näherung · lokale JPL-Daten beschädigt oder unlesbar";
        caption(GetDlgItem(timeDialog_,IDC_PROVIDER),info);
        if (!initialize) return;
        SYSTEMTIME date{};
        date.wYear=WORD(c.year); date.wMonth=WORD(c.month); date.wDay=WORD(c.day);
        DateTime_SetSystemtime(GetDlgItem(timeDialog_,IDC_DATE),GDT_VALID,&date);
        swprintf_s(value,L"%02d:%02d:%02d",c.hour,c.minute,int(c.second));
        SetDlgItemTextW(timeDialog_,IDC_UTC_TIME,value);
        const auto combo=GetDlgItem(timeDialog_,IDC_FACTOR);
        for (auto item : timeFactors)
            SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(item));
        swprintf_s(value,L"%.9g",p.realTime || p.daysPerSecond==0 ? 1. : std::abs(p.daysPerSecond)*86400);
        caption(combo,value);
        CheckDlgButton(timeDialog_,IDC_SAVE_TIME,saveInstant_ ? BST_CHECKED : BST_UNCHECKED);
    }
    void timeAction(int id,HWND factorEditor=nullptr) {
        if (!isExplorer() || !std::holds_alternative<SolarExplorer>(preview_->source())) return;
        if (!factorEditor) factorEditor=GetDlgItem(timeDialog_,IDC_FACTOR);
        auto day=preview_->solarDay();
        double rate=0;
        if (id==IDC_SET_DATE) {
            SYSTEMTIME date{};
            const auto time=textOf(GetDlgItem(timeDialog_,IDC_UTC_TIME));
            astro::Civil c{}; wchar_t sep1{},sep2{},extra{};
            std::wistringstream fields(time);
            if (DateTime_GetSystemtime(GetDlgItem(timeDialog_,IDC_DATE),&date)!=GDT_VALID ||
                !(fields>>c.hour>>sep1>>c.minute>>sep2>>c.second) || sep1!=L':' || sep2!=L':' || (fields>>extra))
                throw std::invalid_argument("Uhrzeit als HH:MM:SS eingeben.");
            c.year=date.wYear; c.month=date.wMonth; c.day=date.wDay;
            const auto parsed=astro::fromCivil(c);
            if (!parsed) throw std::invalid_argument("Datum oder Uhrzeit außerhalb des gültigen Bereichs.");
            day=*parsed;
        } else if (id==IDC_PRESENT) day=astro::nowDay();
        else if (id==IDC_RATE_ONE) {
            caption(factorEditor,L"1");
            rate=1./86400.;
        } else if (id==IDC_BACKWARD || id==IDC_FORWARD) {
            const double factor=decimal(textOf(factorEditor));
            if (factor<=0 || factor>2592000) throw std::invalid_argument("Zeitfaktor über 0 bis 2592000 eingeben.");
            rate=(id==IDC_BACKWARD ? -factor : factor)/86400.;
        }
        setAstronomicalTime(day,rate,id==IDC_PRESENT);
        if (timeDialog_) caption(GetDlgItem(timeDialog_,IDC_TIME_ERROR),L"");
    }
    static INT_PTR CALLBACK clockProcedure(HWND window,UINT msg,WPARAM wp,LPARAM lp) noexcept {
        auto self=reinterpret_cast<Manager*>(GetWindowLongPtrW(window,DWLP_USER));
        try {
            if (msg==WM_INITDIALOG) {
                self=reinterpret_cast<Manager*>(lp);
                SetWindowLongPtrW(window,DWLP_USER,lp);
                self->timeDialog_=window;
                titleBar(window,self->dark_);
                SendDlgItemMessageW(window,IDC_INSTANT,WM_SETFONT,reinterpret_cast<WPARAM>(self->titleFont_),TRUE);
                for (auto id : {IDC_SET_DATE,IDC_PRESENT,IDC_BACKWARD,IDC_FREEZE,IDC_FORWARD,IDC_RATE_ONE,IDCANCEL})
                    self->watchButton(GetDlgItem(window,id));
                DateTime_SetFormat(GetDlgItem(window,IDC_DATE),L"yyyy-MM-dd");
                self->updateTimeDialog(true);
                SetTimer(window,1,250,nullptr);
                return TRUE;
            }
            if (!self) return FALSE;
            if (msg==WM_DRAWITEM) return self->drawButton(*reinterpret_cast<const DRAWITEMSTRUCT*>(lp));
            if (msg==WM_NOTIFY && reinterpret_cast<const NMHDR*>(lp)->idFrom==IDC_SAVE_TIME &&
                reinterpret_cast<const NMHDR*>(lp)->code==NM_CUSTOMDRAW) {
                SetWindowLongPtrW(window,DWLP_MSGRESULT,self->drawCheckbox(*reinterpret_cast<const NMCUSTOMDRAW*>(lp)));
                return TRUE;
            }
            if (msg==WM_CTLCOLORDLG && self->dark_) return reinterpret_cast<INT_PTR>(self->background_);
            if ((msg==WM_CTLCOLORSTATIC || msg==WM_CTLCOLORBTN || msg==WM_CTLCOLOREDIT ||
                 msg==WM_CTLCOLORLISTBOX) && self->dark_) {
                const auto dc=reinterpret_cast<HDC>(wp);
                const int id=GetDlgCtrlID(reinterpret_cast<HWND>(lp));
                const bool field=msg==WM_CTLCOLOREDIT || msg==WM_CTLCOLORLISTBOX;
                SetBkColor(dc,field ? surface : background);
                SetBkMode(dc,field ? OPAQUE : TRANSPARENT);
                SetTextColor(dc,id==IDC_INSTANT ? accent : id==IDC_PROVIDER ? secondary : foreground);
                return reinterpret_cast<INT_PTR>(field ? self->surface_ : self->background_);
            }
            if (msg==WM_TIMER) { self->updateTimeDialog(false); return TRUE; }
            if (msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)) {
                DestroyWindow(window); return TRUE;
            }
            if (msg==WM_NCDESTROY) { self->timeDialog_=nullptr; return FALSE; }
            if (msg==WM_COMMAND && HIWORD(wp)==BN_CLICKED) {
                const int id=LOWORD(wp);
                if (id==IDC_SAVE_TIME) self->saveInstant_=IsDlgButtonChecked(window,id)==BST_CHECKED;
                else if (id==IDC_SET_DATE || (id>=IDC_BACKWARD && id<=IDC_RATE_ONE)) self->timeAction(id);
                else return FALSE;
                return TRUE;
            }
        } catch (...) { caption(GetDlgItem(window,IDC_TIME_ERROR),errorText()); }
        return FALSE;
    }
    void openTimeDialog() {
        if (!std::holds_alternative<SolarExplorer>(preview_->source())) return;
        if (!timeDialog_) {
            const auto window=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_ASTRO_TIME),
                                                hwnd_,clockProcedure,reinterpret_cast<LPARAM>(this));
            winCheck(window!=nullptr,"astronomical time dialog");
            ShowWindow(window,SW_SHOW);
        } else SetForegroundWindow(timeDialog_);
    }
    solar::Navigation cameraNavigation() {
        int focus=int(integer(navField(L"focusBody"),0,solar::count-1));
        const int satellite=int(integer(navField(L"focusSatellite"),0,999999999));
        focus=galactic::navigationId(focus,navField(L"satelliteGroup")!=L"0",satellite,int(integer(navField(L"galacticTarget"),0,galactic::count-1)));
        return {focus,decimal(navField(L"logDistance")),
                decimal(navField(L"yaw")),decimal(navField(L"pitch")),decimal(navField(L"cameraSpeed"))};
    }
    void writeCameraFields(const solar::Navigation& camera) {
        const int target=galactic::isPick(camera.focus) ? camera.focus-galactic::firstPick : 0;
        navField(L"galacticTarget")=std::to_wstring(target);
        navField(L"focusSatellite")=std::to_wstring(!target && camera.focus>=solar::count ? camera.focus-solar::count : 0);
        navField(L"focusBody")=std::to_wstring(target ? int(solar::sun) : camera.focus>=solar::count ? int(solar::earth) : camera.focus);
        navField(L"logDistance")=std::to_wstring(camera.zoom);
        navField(L"pitch")=std::to_wstring(camera.pitch);
        navField(L"yaw")=std::to_wstring(camera.yaw);
        navField(L"planetObservation")=L"0";
        navField(L"siteView")=L"0";
    }
    void cameraNavigation(const solar::Navigation& camera) {
        writeCameraFields(camera);
        syncParameter();
        edited(true,1);
    }
    void selectDestination(int id) {
        const auto box=at(destinationId);
        constexpr int permanent=solar::count+int(galactic::count)-1;
        if(SendMessageW(box,CB_GETCOUNT,0,0)>permanent) SendMessageW(box,CB_DELETESTRING,permanent,0);
        if(galactic::isPick(id)) {choose(destinationId,solar::count+id-galactic::firstPick-1);return;}
        if(id>=solar::count) {
            const auto* scene=std::get_if<SolarExplorer>(&preview_->source());
            const auto label=scene ? std::wstring(winrt::to_hstring(scene->objectName(id))) : L"NORAD "+std::to_wstring(id-solar::count);
            SendMessageW(box,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
            SendMessageW(box,CB_SETITEMDATA,permanent,id);
            choose(destinationId,permanent);
        } else choose(destinationId,id);
    }
    void satelliteDialog() {
        if(!isExplorer()) return;
        auto settings=chooseSatellite(hwnd_,preview_->spec().params);
        if(!settings) return;
        navField(L"satelliteGroup")=std::to_wstring(settings->group);
        navField(L"satelliteOrbit")=settings->orbit ? L"true" : L"false";
        navField(L"satelliteRevision")=std::to_wstring(settings->revision);
        focusBody(settings->norad ? solar::count+settings->norad : int(solar::earth));
        if(settings->present) timeAction(IDC_PRESENT,at(inlineFactorId));
        else if(settings->epoch) setAstronomicalTime(*settings->epoch,0.,false);
    }
    void focusBody(int id,bool overview=false) {
        if (!isExplorer() || id<0) return;
        const bool center=id==galactic::pickId(galactic::galacticCenter);
        if (!overview && (id<solar::count || center) && navField(L"siteView")==L"2") {
            selectDestination(id);
            navField(L"galacticTarget")=std::to_wstring(center ? int(galactic::galacticCenter) : 0);
            if (!center) navField(L"focusBody")=std::to_wstring(id);
            eventPreviewOnly();
            syncParameter();
            edited(false,1);
            return;
        }
        const auto* scene=std::get_if<SolarExplorer>(&preview_->source());
        auto camera=cameraNavigation();
        camera.target(id,overview,scene ? scene->overviewZoom() : solar::systemZoom);
        selectDestination(id);
        cameraNavigation(camera);
    }
    void returnToEarth() {
        if (!isExplorer()) return;
        if (navField(L"siteView")!=L"0") eventPreviewOnly();
        auto camera=cameraNavigation();
        camera.returnToEarth();
        selectDestination(camera.focus);
        cameraNavigation(camera);
    }
    static constexpr std::array eventNames{
        L"8. April 2024 · Totale Sonnenfinsternis",
        L"6. Februar 2027 · Ringförmige Sonnenfinsternis",
        L"8. November 2022 · Totale Mondfinsternis",
        L"21. September 2025 · Saturn-Opposition",
        L"21. Dezember 2020 · Jupiter und Saturn"};
    static_assert(eventNames.size()==size_t(astro::EventId::count));
    static constexpr int timelineSteps=4096;
    std::optional<astro::EventId> eventSelection() const {
        const auto row=size_t(SendDlgItemMessageW(eventWindow_,IDC_EVENT_LIST,LB_GETCURSEL,0,0));
        if (row>=eventNames.size()) return {};
        return astro::EventId(row);
    }
    static std::wstring eventUtc(double day,bool date=false) {
        const auto time=astro::civilAt(day);
        auto clock=std::format(L"{:02}:{:02}:{:02}",time.hour,time.minute,int(time.second));
        if (date) return std::format(L"{:02}.{:02}.{:04} {}",time.day,time.month,time.year,clock);
        return clock;
    }
    void eventTimelineControls(bool selectionChanged=false) {
        if (!isExplorer()) { DestroyWindow(eventWindow_); return; }
        const auto event=eventSelection();
        const auto timeline=event ? astro::eventTimeline(*event) : std::nullopt;
        const auto lunar=event==astro::EventId::november2022 ? astro::lunarContacts() : std::nullopt;
        const auto planets=event ? astro::planetEvent(*event) : std::nullopt;
        const bool pair=event==astro::EventId::jupiterSaturn2020;
        const bool solarTrack=event==astro::EventId::april2024 || event==astro::EventId::february2027;
        const bool active=timeline && event==activeEvent_ && std::holds_alternative<SolarExplorer>(preview_->source());
        const auto slider=GetDlgItem(eventWindow_,IDC_EVENT_TIME);
        if (selectionChanged) {
            EnableWindow(GetDlgItem(eventWindow_,IDOK),bool(timeline));
            EnableWindow(slider,bool(timeline));
            ShowWindow(GetDlgItem(eventWindow_,IDC_EVENT_TRACK),solarTrack ? SW_SHOW : SW_HIDE);
            EnableWindow(GetDlgItem(eventWindow_,IDC_EVENT_TRACK),timeline && solarTrack);
            ShowWindow(GetDlgItem(eventWindow_,IDC_EVENT_PERSPECTIVE),pair ? SW_SHOW : SW_HIDE);
            caption(GetDlgItem(eventWindow_,IDC_EVENT_STATUS),!event ? L"Ereignis auswählen." :
                !timeline ? L"Ereignis mit den lokalen JPL-Daten nicht verfügbar." :
                pair ? L"Erdsicht · Minimum der scheinbaren Winkeldistanz." :
                planets ? L"Erdsicht · 180° Unterschied der scheinbaren ekliptikalen Längen." :
                lunar ? L"Globale Kontakte (UTC) · Farbe im Kernschatten stilisiert." :
                *event==astro::EventId::february2027 ? L"Globale Kontakte (UTC) · Erdrotation aus IERS-Prognose." :
                L"Globale Kontakte (UTC) · vom ersten bis zum letzten Halbschattenkontakt.");
            SendMessageW(slider,TBM_CLEARTICS,TRUE,0);
            const auto details=lunar ?
                std::format(L"Kernschatten: Eintritt {} · Austritt {}\r\nTotalität: Beginn {} · Ende {}",
                    eventUtc(lunar->umbraStart),eventUtc(lunar->umbraEnd),eventUtc(lunar->totalStart),eventUtc(lunar->totalEnd)) :
                planets ? (pair ? std::format(L"Minimum {:.3f}′ · Abstand im Raum {:.2f} AE",
                    planets->separationRadians*10800./std::numbers::pi,planets->distanceKm/galactic::auKm) :
                    std::format(L"Elongation {:.3f}° · Abstand zur Erde {:.2f} AE",
                        planets->separationRadians*180./std::numbers::pi,planets->distanceKm/galactic::auKm)) : L"";
            caption(GetDlgItem(eventWindow_,IDC_EVENT_PHASES),details);
            if (timeline) {
                const auto marks=planets ? std::format(L"Zeitfenster (UTC) {} bis {}\r\n{} {} UTC",
                    eventUtc(timeline->start,true),eventUtc(timeline->end,true),pair ? L"Winkelminimum" : L"Opposition",
                    eventUtc(timeline->peak,true)) :
                    std::format(L"Beginn {}   ·   Maximum {}   ·   Ende {}",eventUtc(timeline->start),
                                eventUtc(timeline->peak),eventUtc(timeline->end));
                caption(GetDlgItem(eventWindow_,IDC_EVENT_MARKS),marks);
                const int peak=int(std::lround((timeline->peak-timeline->start)/(timeline->end-timeline->start)*timelineSteps));
                SendMessageW(slider,TBM_SETTIC,0,peak);
                if (lunar) for (const double day : {lunar->umbraStart,lunar->totalStart,lunar->totalEnd,lunar->umbraEnd})
                    SendMessageW(slider,TBM_SETTIC,0,int(std::lround((day-timeline->start)/(timeline->end-timeline->start)*timelineSteps)));
                SendMessageW(slider,TBM_SETPOS,TRUE,peak);
            } else caption(GetDlgItem(eventWindow_,IDC_EVENT_MARKS),L"");
            CheckDlgButton(eventWindow_,IDC_EVENT_TRACK,navField(L"eclipseTrack")==L"true" ? BST_CHECKED : BST_UNCHECKED);
        }
        for (const int id : {IDC_EVENT_BACK,IDC_EVENT_PAUSE,IDC_EVENT_PLAY}) EnableWindow(GetDlgItem(eventWindow_,id),active);
        EnableWindow(GetDlgItem(eventWindow_,IDC_EVENT_PERSPECTIVE),active && pair);
        if (pair) caption(GetDlgItem(eventWindow_,IDC_EVENT_PERSPECTIVE),
            navField(L"planetObservation")==L"0" ? L"Erdsicht" : L"Systemansicht");
        if (active) {
            const auto time=preview_->solarDay();
            const double fraction=std::clamp((time-timeline->start)/(timeline->end-timeline->start),0.,1.);
            if (GetCapture()!=slider) SendMessageW(slider,TBM_SETPOS,TRUE,int(std::lround(fraction*timelineSteps)));
            auto stamp=eventUtc(time,true)+L" UTC";
            if (lunar) {
                if (time<timeline->start || time>timeline->end) stamp+=L" · außerhalb der Finsternis";
                else if (time>=lunar->totalStart && time<=lunar->totalEnd) stamp+=L" · Totalität";
                else if (time>=lunar->umbraStart && time<=lunar->umbraEnd) stamp+=L" · teilweise im Kernschatten";
                else stamp+=L" · Halbschatten";
            }
            caption(GetDlgItem(eventWindow_,IDC_EVENT_CURSOR),stamp);
        } else caption(GetDlgItem(eventWindow_,IDC_EVENT_CURSOR),L"Vorschau unverändert");
    }
    void eventPreviewOnly() {
        KillTimer(hwnd_,desktopTimer);
        pendingLive_=false;
        check(liveId,false);
    }
    void seekEvent(astro::EventId event,double time,bool resetCamera) {
        const auto planets=astro::planetEvent(event);
        const bool local=navField(L"siteView")==L"2" && effectiveSite().has_value();
        if (resetCamera || activeEvent_!=event) {
            auto camera=cameraNavigation();
            camera.returnToEarth();
            if (planets) camera.focus=event==astro::EventId::saturn2025 ? solar::saturn : solar::jupiter;
            else {
                if (event==astro::EventId::november2022) camera.focus=solar::moon;
                camera.zoom=std::log10(3.*solar::body(camera.focus).radiusKm);
                const auto view=astro::eventView(event).value();
                camera.yaw=view.yaw;
                camera.pitch=view.pitch;
            }
            selectDestination(camera.focus);
            writeCameraFields(camera);
            if (local) {
                navField(L"siteView")=L"2";
                if (camera.focus==solar::earth) selectDestination(solar::sun);
                if (camera.focus==solar::earth) navField(L"focusBody")=std::to_wstring(solar::sun);
            } else if (planets) navField(L"planetObservation")=event==astro::EventId::saturn2025 ? L"1" : L"2";
        }
        activeEvent_=event;
        eventPreviewOnly();
        navField(L"eclipseTrack")=(event==astro::EventId::april2024 || event==astro::EventId::february2027) &&
            IsDlgButtonChecked(eventWindow_,IDC_EVENT_TRACK)==BST_CHECKED ? L"true" : L"false";
        caption(at(inlineFactorId),planets ? L"20000" : L"1000");
        resumeTimeAction_=IDC_FORWARD;
        setAstronomicalTime(time,0.,false,false);
        caption(GetDlgItem(eventWindow_,IDC_EVENT_CURSOR),eventUtc(time,true)+L" UTC");
    }
    void switchConjunctionView() {
        const bool fromEarth=navField(L"planetObservation")!=L"0";
        const auto* scene=std::get_if<SolarExplorer>(&preview_->source());
        auto camera=cameraNavigation();
        camera.returnToEarth();
        if (fromEarth) camera.target(solar::sun,true,scene ? scene->overviewZoom() : solar::systemZoom);
        else camera.focus=solar::jupiter;
        selectDestination(camera.focus);
        writeCameraFields(camera);
        if (fromEarth) navField(L"orbitLines")=L"true";
        else navField(L"planetObservation")=L"2";
        eventPreviewOnly();
        syncParameter();
        edited(false,1);
    }
    static INT_PTR CALLBACK eventDialog(HWND window,UINT message,WPARAM wp,LPARAM lp) noexcept {
        auto* self=reinterpret_cast<Manager*>(GetWindowLongPtrW(window,DWLP_USER));
        try {
        if (message==WM_INITDIALOG) {
            self=reinterpret_cast<Manager*>(lp);
            self->eventWindow_=window;
            SetWindowLongPtrW(window,DWLP_USER,lp);
            for (const auto* name : eventNames)
                SendDlgItemMessageW(window,IDC_EVENT_LIST,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
            SendDlgItemMessageW(window,IDC_EVENT_TIME,TBM_SETRANGEMAX,TRUE,timelineSteps);
            SetTimer(window,1,125,nullptr);
            self->eventTimelineControls(true);
            return TRUE;
        }
        if (!self) return FALSE;
        if (message==WM_NCDESTROY) { self->eventWindow_=nullptr; return FALSE; }
        if (message==WM_CLOSE || (message==WM_COMMAND && LOWORD(wp)==IDCANCEL)) {
            DestroyWindow(window); return TRUE;
        }
        if (message==WM_TIMER) { self->eventTimelineControls(); return TRUE; }
        if (!self->isExplorer()) return FALSE;
        if (message==WM_COMMAND && LOWORD(wp)==IDC_EVENT_LIST && HIWORD(wp)==LBN_SELCHANGE) {
            self->eventTimelineControls(true); return TRUE;
        }
        if (message==WM_COMMAND || message==WM_HSCROLL) {
            const auto event=self->eventSelection();
            const auto timeline=event ? astro::eventTimeline(*event) : std::nullopt;
            if (!timeline) return FALSE;
            if (message==WM_HSCROLL && LOWORD(wp)!=TB_ENDTRACK) {
                const double position=double(SendDlgItemMessageW(window,IDC_EVENT_TIME,TBM_GETPOS,0,0))/timelineSteps;
                self->seekEvent(*event,std::lerp(timeline->start,timeline->end,position),false);
            } else if (message==WM_COMMAND) switch (LOWORD(wp)) {
                case IDOK: self->seekEvent(*event,timeline->peak,true); break;
                case IDC_EVENT_BACK: case IDC_EVENT_PAUSE: case IDC_EVENT_PLAY:
                    if (self->activeEvent_==event) {
                        const auto day=self->preview_->solarDay();
                        const int id=LOWORD(wp);
                        const double multiplier=astro::planetEvent(*event) ? 20000. : 1000.;
                        const double rate=(id==IDC_EVENT_BACK ? -multiplier : id==IDC_EVENT_PLAY ? multiplier : 0.)/astro::secondsPerDay;
                        self->eventPreviewOnly();
                        self->setAstronomicalTime(day,rate,false,false);
                    }
                    break;
                case IDC_EVENT_TRACK:
                    self->eventPreviewOnly();
                    self->navField(L"eclipseTrack")=IsDlgButtonChecked(window,IDC_EVENT_TRACK)==BST_CHECKED ? L"true" : L"false";
                    self->edited(false,1);
                    break;
                case IDC_EVENT_PERSPECTIVE:
                    if (self->activeEvent_==event && event==astro::EventId::jupiterSaturn2020)
                        self->switchConjunctionView();
                    break;
                default: return FALSE;
            }
            return TRUE;
        }
        } catch (...) { caption(GetDlgItem(window,IDC_EVENT_STATUS),errorText()); }
        return FALSE;
    }
    void openEvents() {
        if (!isExplorer()) return;
        if (eventWindow_) { SetForegroundWindow(eventWindow_); return; }
        const auto window=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_ASTRO_EVENTS),
            hwnd_,eventDialog,reinterpret_cast<LPARAM>(this));
        winCheck(window!=nullptr,"event timeline dialog");
        RECT parent{},dialog{};
        GetWindowRect(hwnd_,&parent);
        GetWindowRect(window,&dialog);
        MONITORINFO m{sizeof(m)};
        if (GetMonitorInfoW(MonitorFromWindow(hwnd_,MONITOR_DEFAULTTONEAREST),&m))
            SetWindowPos(window,nullptr,std::max(m.rcWork.left,std::min(parent.right+8,m.rcWork.right-(dialog.right-dialog.left))),
                parent.top+40,0,0,SWP_NOSIZE | SWP_NOZORDER);
        ShowWindow(window,SW_SHOW);
    }
    std::optional<astro::ObserverSite> effectiveSite() const {
        const auto live=windowsLocation_.usableSite();
        return live ? live : manualSite_;
    }
    void refreshSite() {
        preview_->observerSite(effectiveSite());
        if (!siteWindow_) return;
        const auto state=windowsLocation_.state();
        std::wstring status;
        switch (state) {
        case LocationState::off: status=manualSite_ ? L"Quelle: manueller Ort" : L"Kein manueller Ort gespeichert."; break;
        case LocationState::pending: status=L"Windows-Standort wird abgefragt."; break;
        case LocationState::denied: status=L"Windows-Standortzugriff verweigert oder deaktiviert."; break;
        case LocationState::unavailable: status=L"Windows liefert keine Standortposition."; break;
        case LocationState::current: status=L"Quelle: Windows"; break;
        case LocationState::coarse: status=L"Quelle: Windows · grobe Position"; break;
        case LocationState::stale: status=L"Windows-Position ist veraltet."; break;
        }
        if (const auto& fix=windowsLocation_.fix(); fix && state!=LocationState::unavailable)
            status+=std::format(L" · {} · ±{:.0f} m · {} s alt",locationSourceName(fix->source),
                fix->accuracyMetres,std::max<int64_t>(0,fix->age.count()));
        if (state!=LocationState::off && !windowsLocation_.usableSite() && manualSite_) status+=L"\r\nManueller Ort aktiv.";
        caption(GetDlgItem(siteWindow_,IDC_SITE_SOURCE),status);
        for (const int id : {IDC_SITE_GLOBE,IDC_SITE_SKY}) EnableWindow(GetDlgItem(siteWindow_,id),effectiveSite().has_value());
        EnableWindow(GetDlgItem(siteWindow_,IDC_SITE_DELETE),manualSite_.has_value());
    }
    void siteFields() {
        if (!siteWindow_) return;
        caption(GetDlgItem(siteWindow_,IDC_SITE_LAT),manualSite_ ? std::format(L"{}",manualSite_->latitude) : L"");
        caption(GetDlgItem(siteWindow_,IDC_SITE_LON),manualSite_ ? std::format(L"{}",manualSite_->longitude) : L"");
        CheckDlgButton(siteWindow_,IDC_SITE_WINDOWS,windowsLocation_.enabled() ? BST_CHECKED : BST_UNCHECKED);
    }
    void saveSite(std::optional<astro::ObserverSite> site) {
        control::saveObserverSite(control::storeRoot(),site);
        if (site) {
            windowsLocation_.stop();
            KillTimer(hwnd_,locationTimer);
        }
        manualSite_=site;
        eventPreviewOnly();
        siteFields();
        refreshSite();
    }
    void viewSite(int mode) {
        if (!isExplorer() || !effectiveSite()) return;
        auto camera=cameraNavigation();
        const int previous=camera.focus;
        camera.returnToEarth();
        if (mode==2) camera.focus=previous>=0 && previous<solar::count && previous!=solar::earth ? previous : solar::sun;
        selectDestination(camera.focus);
        writeCameraFields(camera);
        navField(L"siteView")=std::to_wstring(mode);
        eventPreviewOnly();
        syncParameter();
        edited(false,1);
    }
    static INT_PTR CALLBACK siteDialog(HWND window,UINT message,WPARAM wp,LPARAM lp) noexcept {
        auto* self=reinterpret_cast<Manager*>(GetWindowLongPtrW(window,DWLP_USER));
        try {
            if (message==WM_INITDIALOG) {
                self=reinterpret_cast<Manager*>(lp);
                self->siteWindow_=window;
                SetWindowLongPtrW(window,DWLP_USER,lp);
                self->siteFields();
                self->refreshSite();
                return TRUE;
            }
            if (!self) return FALSE;
            if (message==WM_NCDESTROY) { self->siteWindow_=nullptr; return FALSE; }
            if (message==WM_CLOSE) { DestroyWindow(window); return TRUE; }
            if (message!=WM_COMMAND) return FALSE;
            switch (LOWORD(wp)) {
            case IDCANCEL: DestroyWindow(window); return TRUE;
            case IDC_SITE_SAVE: {
                const astro::ObserverSite site{decimal(textOf(GetDlgItem(window,IDC_SITE_LAT))),
                                               decimal(textOf(GetDlgItem(window,IDC_SITE_LON)))};
                if (!astro::validSite(site)) {
                    caption(GetDlgItem(window,IDC_SITE_SOURCE),L"Breitengrad −90 bis 90, Längengrad −180 bis 180.");
                    return TRUE;
                }
                self->saveSite(site);
                return TRUE;
            }
            case IDC_SITE_DELETE: self->saveSite({}); return TRUE;
            case IDC_SITE_GLOBE: self->viewSite(1); return TRUE;
            case IDC_SITE_SKY: self->viewSite(2); return TRUE;
            case IDC_SITE_WINDOWS:
                self->eventPreviewOnly();
                if (IsDlgButtonChecked(window,IDC_SITE_WINDOWS)==BST_CHECKED) {
                    self->windowsLocation_.start();
                    SetTimer(self->hwnd_,locationTimer,500,nullptr);
                } else {
                    self->windowsLocation_.stop();
                    KillTimer(self->hwnd_,locationTimer);
                }
                self->refreshSite();
                return TRUE;
            }
        } catch (...) { caption(GetDlgItem(window,IDC_SITE_SOURCE),L"Standort konnte nicht verarbeitet werden. Prüfe die Eingabe oder den lokalen Speicher."); }
        return FALSE;
    }
    void openSite() {
        if (!isExplorer()) return;
        if (siteWindow_) { SetForegroundWindow(siteWindow_); return; }
        const auto window=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_OBSERVER_SITE),
            hwnd_,siteDialog,reinterpret_cast<LPARAM>(this));
        winCheck(window!=nullptr,"observer site dialog");
        ShowWindow(window,SW_SHOW);
    }
    void navigate(UINT msg,WPARAM wp,LPARAM lp) {
        if (!isExplorer() || preview_->spec().type!=SourceType::solarExplorer) return;
        const auto mouse=MAKEPOINTS(lp);
        const auto& scene=std::get<SolarExplorer>(preview_->source());
        if (msg==explorerContext) {
            const auto point=preview_->worldPoint(mouse);
            const auto site=scene.earthSurfaceAt(point);
            if (!site) return;
            const auto menu=CreatePopupMenu();
            if (!menu) return;
            if (scene.atSiteMarker(point)) AppendMenuW(menu,MF_STRING,1,L"Himmel von hier");
            AppendMenuW(menu,MF_STRING,2,L"Hier als manuellen Ort speichern");
            POINT screen{mouse.x,mouse.y};
            ClientToScreen(preview_->window(),&screen);
            const auto choice=TrackPopupMenu(menu,TPM_RETURNCMD | TPM_RIGHTBUTTON,screen.x,screen.y,0,hwnd_,nullptr);
            DestroyMenu(menu);
            if (choice==1) viewSite(2);
            if (choice==2) saveSite(site);
            return;
        }
        if (msg==explorerPick) {
            const int id=preview_->pick(mouse);
            if (id<0) return;
            if (wp) focusBody(id);
            else {
                selectDestination(id);
                status(L"Ausgewählt · "+std::wstring(winrt::to_hstring(std::get<SolarExplorer>(preview_->source()).objectName(id))));
            }
            return;
        }
        if (navField(L"siteView")==L"2") return;
        auto camera=cameraNavigation();
        if (msg==explorerWheel) {
            camera.wheel(GET_WHEEL_DELTA_WPARAM(wp)/double(WHEEL_DELTA));
            if (navField(L"siteView")==L"1") {
                navField(L"logDistance")=std::format(L"{}",camera.zoom);
                eventPreviewOnly();
                syncParameter();
                edited(false,1);
                return;
            }
        }
        else camera.drag({mouse.x*96./dpi_,mouse.y*96./dpi_});
        cameraNavigation(camera);
    }
    void showPage(Page page) {
        page_=page;
        if (page==Page::explorer && !isExplorer() && !items_.empty()) {
            const auto cosmic=[](const Item& entry) { return entry.id==L"builtin.solar_explorer" && entry.preset.empty(); };
            if (std::ranges::none_of(visible_,[&](size_t index) { return cosmic(items_[index]); }))
                check(onlyFavoritesId,false);
            listItems(L"builtin.solar_explorer");
        }
        layout();
        refresh();
        updateMap();
    }
    void editLegacyTime(const ParamField& field) {
        if (!isExplorer() || (field.id!=L"daysPerSecond" && field.id!=L"epochDay")) return;
        if (field.id==L"daysPerSecond" && std::holds_alternative<SolarExplorer>(preview_->source()) &&
            (preview_->spec().params.realTime || preview_->spec().params.clockReference!=0))
            navField(L"epochDay")=std::wstring(num(preview_->solarDay()).Stringify());
        navField(L"realTime")=L"false";
        navField(L"clockReference")=L"0";
    }
    void onCommand(int id,int notification) {
        if (suppressed_ || !preview_) return;
        if (id==valueId && notification==EN_CHANGE) {
            if (const auto* field = selectedParameter()) {
                const auto value = textOf(at(valueId));
                parameterText_.at(size_t(choice(parameterId))) = value;
                editLegacyTime(*field);
                if (field->step>0) {
                    try {
                        const auto v = std::clamp(decimal(value),field->minimum,field->maximum);
                        SendMessageW(at(valueSliderId),TBM_SETPOS,TRUE,LPARAM(std::llround((v-field->minimum)/field->step)));
                    } catch (const std::exception&) {}
                }
                edited(true,field->id==L"sizeCells" ? 130 : 1);
            }
            return;
        }
        if (notification==EN_CHANGE && (id==speedId || id==fgId || id==bgId || id==originId)) {
            if (id==speedId) {
                try {
                    const auto speed = integer(textOf(at(speedId)),1,PlaybackTime::maxSpeed);
                    SendMessageW(at(sliderId),TBM_SETPOS,TRUE,LPARAM(std::clamp<int64_t>(speed,250,3000)));
                    preview_->speed(speed);
                } catch (...) {}
            }
            edited();
            return;
        }
        if (id==fpsId && (notification==CBN_EDITCHANGE || notification==CBN_SELCHANGE)) {
            edited();
            return;
        }
        if (notification==CBN_SELCHANGE) {
            if (id==parameterId) { syncParameter(); layout(); }
            if (id==valueChoiceId && selectedParameter() && choice(valueChoiceId)>=0) {
                parameterText_.at(size_t(choice(parameterId))) = std::to_wstring(choice(valueChoiceId));
                if (isExplorer() && selectedParameter()->id==L"focusBody") focusBody(choice(valueChoiceId));
                else edited();
            }
            if (id==paletteId && choice(paletteId)>0) {
                constexpr const wchar_t* palettes[][2]{
                    {L"#6CE8BD",L"#09131B"}, {L"#A6C9FF",L"#080E23"},
                    {L"#FFA35B",L"#210C17"}, {L"#E6E6E6",L"#111111"}};
                const auto& colors = palettes[choice(paletteId)-1];
                suppressed_ = true;
                caption(at(fgId),colors[0]);
                caption(at(bgId),colors[1]);
                choose(paletteId,0);
                suppressed_ = false;
                edited();
            }
            if (id==sortId) listItems(selectedKey_);
            if (id==profileId) updateState();
            if (id==mapModeId) InvalidateRect(hwnd_,&mapArea_,TRUE);
            return;
        }
        if (notification!=BN_CLICKED) return;
        switch (id) {
        case astroId: openTimeDialog(); break;
        case eventsId: openEvents(); break;
        case siteId: openSite(); break;
        case inlineBackId: timeAction(IDC_BACKWARD,at(inlineFactorId)); break;
        case inlineForwardId: timeAction(IDC_FORWARD,at(inlineFactorId)); break;
        case inlineNowId: timeAction(IDC_PRESENT,at(inlineFactorId)); break;
        case inlinePauseId:
            if (std::holds_alternative<SolarExplorer>(preview_->source())) {
                const auto& p=preview_->spec().params;
                timeAction(!p.realTime && p.daysPerSecond==0 ? resumeTimeAction_ : IDC_FREEZE,at(inlineFactorId));
            }
            break;
        case satellitesId: satelliteDialog(); break;
        case focusId: {
            const auto box=at(destinationId);
            const auto query=textOf(box);
            if(const int star=galactic::starAlias(query)) {
                focusBody(galactic::pickId(star));
                break;
            }
            auto index=SendMessageW(box,CB_FINDSTRINGEXACT,WPARAM(-1),LPARAM(query.c_str()));
            if(index==CB_ERR && !query.empty())
                index=SendMessageW(box,CB_FINDSTRING,WPARAM(-1),LPARAM(query.c_str()));
            if(index==CB_ERR) status(L"Kein Ziel gefunden. Suche nach Name oder HIP-ID.");
            else focusBody(index<solar::count ? int(index) : int(SendMessageW(box,CB_GETITEMDATA,index,0)));
            break;
        }
        case earthId: returnToEarth(); break;
        case systemId: focusBody(solar::sun,true); break;
        case valueCheckId:
            if (selectedParameter()) {
                parameterText_.at(size_t(choice(parameterId))) = checked(valueCheckId) ? L"true" : L"false";
                edited();
            }
            break;
        case fgPickerId: case bgPickerId: pickColor(id==fgPickerId ? fgId : bgId); break;
        case defaultsId:
            if (editor_) {
                loadParameters(editor_,json::JsonObject{});
                edited(false);
            }
            break;
        case explorerPageId: showPage(Page::explorer); break;
        case libraryId: showPage(Page::library); break;
        case parametersPageId: showPage(Page::parameters); break;
        case wallpaperPageId: showPage(Page::wallpaper); break;
        case monitorsId: showPage(Page::monitors); break;
        case generalId: showPage(Page::general); break;
        case pauseId:
            preview_->pause(!preview_->paused());
            caption(at(pauseId),preview_->paused() ? L"Vorschau fortsetzen" : L"Vorschau pausieren");
            refresh(); break;
        case resetId:
            dirty_ = false; valid_ = true; base_ = state_;
            loadControls(true); schedulePreview(); updateState();
            status(L"Entwurf zurückgesetzt");
            break;
        case onlyFavoritesId: listItems(selectedKey_); break;
        case loopId: edited(); break;
        case applyId: apply(); break;
        case profileApplyId: apply(true); break;
        case connectId:
            if (FindWindowW(L"PaperEngine.Spanning.Controller",nullptr)) {
                connection_->reconnect();
                status(L"Verbindung zur bestehenden Runtime wird geprüft …");
            } else if (connection_->starting()) status(L"Runtime startet …");
            else status(L"Runtime konnte nicht gestartet werden.");
            break;
        case desktopPauseId:
            if (connected_) {
                auto request = control::message(L"SetPaused",control::uuid());
                request.SetNamedValue(L"paused",flag(!state_.GetNamedBoolean(L"manualPaused")));
                connection_->send(request);
            }
            break;
        case exitId: if (connected_) connection_->send(control::message(L"Shutdown",control::uuid())); break;
        case importId:
            if (auto file = chooseClip(hwnd_); !file.empty()) {
                status(L"Clip wird geprüft …");
                libraryJob([file] { return importClip(file); });
            }
            break;
        case favoriteId:
            if (const auto* selected = item()) {
                auto itemId = std::wstring(key(*selected));
                const bool favorite = !selected->favorite;
                libraryJob([itemId,favorite] { setFavorite(itemId,favorite); return itemId; });
            }
            break;
        case savePresetId: case duplicateId:
            if (const auto* selected = item()) {
                const auto name = id==duplicateId ? selected->name.substr(0,120)+L" (Kopie)" : textOf(at(presetNameId));
                const auto snapshot=changes();
                if (id==savePresetId && isExplorer() && std::holds_alternative<SolarExplorer>(preview_->source())) {
                    const auto animation=snapshot.GetNamedObject(L"animation");
                    if (saveInstant_) {
                        animation.SetNamedValue(L"epochDay",num(preview_->solarDay()));
                        animation.SetNamedValue(L"realTime",flag(false));
                        if (preview_->spec().params.realTime) animation.SetNamedValue(L"daysPerSecond",num(1./86400));
                        animation.SetNamedValue(L"clockReference",num(0));
                    } else for (auto k : {L"epochDay",L"realTime",L"daysPerSecond",L"clockReference"}) animation.Remove(k);
                }
                const auto data = id==duplicateId ? selected->changes : std::wstring(snapshot.Stringify());
                libraryJob([selected=*selected,name,data] { return savePreset(selected,name,json::JsonObject::Parse(data)); });
            }
            break;
        }
    }
    LRESULT dispatch(UINT msg,WPARAM wp,LPARAM lp) {
        switch (msg) {
        case explorerWheel: case explorerDrag: case explorerPick: case explorerContext: navigate(msg,wp,lp); return 0;
        case WM_CREATE: dpi_ = GetDpiForWindow(hwnd_); create(); fonts(); theme(); return 0;
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {dip(890),dip(658)};
            return 0;
        case WM_DPICHANGED: {
            dpi_ = HIWORD(wp);
            fonts();
            const auto& r = *reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd_,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER | SWP_NOACTIVATE);
            RedrawWindow(hwnd_,nullptr,nullptr,RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
            return 0;
        }
        case WM_SIZE: layout(); updateHooks(); refresh(); return 0;
        case WM_MOVE: case WM_SHOWWINDOW: refresh(true); break;
        case WM_ACTIVATE:
            if (connection_ && LOWORD(wp)!=WA_INACTIVE && !connected_) connection_->reconnect();
            refresh(true); break;
        case WM_SETTINGCHANGE: case WM_THEMECHANGED: theme(); break;
        case WM_WTSSESSION_CHANGE:
            if (preview_ && (wp==WTS_SESSION_LOCK || wp==WTS_SESSION_UNLOCK)) {
                locked_ = wp==WTS_SESSION_LOCK;
                preview_->suspend(locked_ || !valid_);
                refresh();
            }
            return 0;
        case WM_TIMER:
            if (wp==editTimer) loadPreview();
            if (wp==desktopTimer) { KillTimer(hwnd_,desktopTimer); if (checked(liveId)) apply(); }
            if (wp==locationTimer) { windowsLocation_.poll(); refreshSite(); }
            return 0;
        case fastPreviewMessage:
            fastPreviewPosted_ = false;
            if (std::exchange(fastPreviewRequested_,false)) loadPreview(true);
            return 0;
        case previewVisibility: eventQueued = false; refresh(true); return 0;
        case connectionMessage: if (connection_) connectionUpdates(); return 0;
        case selectionReadyMessage:
            if (auto loaded=loader_->take(); loaded && loaded->id==loadId_) {
                valid_ = loaded->selection.has_value();
                if (loaded->selection) {
                    preview_->select(std::move(*loaded->selection));
                    preview_->suspend(locked_);
                    refresh();
                } else {
                    status(L"Vorschau abgelehnt · "+std::wstring(winrt::to_hstring(loaded->error)));
                }
                updateState();
            }
            return 0;
        case libraryMessage: {
            std::optional<LibraryResult> result;
            {
                std::lock_guard lock(libraryMutex_);
                result = std::exchange(libraryResult_,{});
            }
            libraryBusy_ = false;
            if (result && result->error.empty() && result->refresh) {
                items_ = std::move(result->items);
                profiles_ = std::move(result->profiles);
                SendMessageW(at(profileId),CB_RESETCONTENT,0,0);
                SendMessageW(at(profileId),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Aktives Profil"));
                for (const auto& profile : profiles_)
                    SendMessageW(at(profileId),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(profile.second.c_str()));
                choose(profileId,0);
                chosen_.reset();
                const wchar_t* initial=page_==Page::explorer ||
                    (connected_ && state_.GetNamedNumber(L"cameraRevision",0)>0) ?
                    L"builtin.solar_explorer" : L"builtin.wave";
                listItems(!result->selected.empty() ? result->selected : selectedKey_.empty() ? initial : selectedKey_);
            } else if (result && !result->error.empty()) status(L"Bibliothek · "+result->error);
            else if (result) {
                std::erase_if(thumbnailIndices_,[](const auto& pair) { return pair.second==I_IMAGENONE; });
                InvalidateRect(list_,nullptr,FALSE);
            }
            return 0;
        }
        case activateMessage:
            if (IsIconic(hwnd_)) ShowWindow(hwnd_,SW_RESTORE);
            SetForegroundWindow(hwnd_);
            return 0;
        case WM_NOTIFY:
            if (reinterpret_cast<const NMHDR*>(lp)->idFrom==listId &&
                reinterpret_cast<const NMHDR*>(lp)->code==LVN_GETDISPINFOW) {
                auto& info = *reinterpret_cast<NMLVDISPINFOW*>(lp);
                if (info.item.mask & LVIF_IMAGE) info.item.iImage = listImage(info.item.iItem);
                return 0;
            }
            if (reinterpret_cast<const NMHDR*>(lp)->code==NM_CUSTOMDRAW) {
                const auto id = reinterpret_cast<const NMHDR*>(lp)->idFrom;
                if (id==listId) return drawLibrary(*reinterpret_cast<const NMLVCUSTOMDRAW*>(lp));
                if (id==onlyFavoritesId || id==liveId || id==loopId || id==valueCheckId)
                    return drawCheckbox(*reinterpret_cast<const NMCUSTOMDRAW*>(lp));
            }
            if (!suppressed_ && reinterpret_cast<const NMHDR*>(lp)->idFrom==listId &&
                reinterpret_cast<const NMHDR*>(lp)->code==LVN_ITEMCHANGED) {
                const auto& change = *reinterpret_cast<const NMLISTVIEW*>(lp);
                if ((change.uNewState & LVIS_SELECTED) && !(change.uOldState & LVIS_SELECTED)) selectRow(change.iItem);
            }
            break;
        case WM_HSCROLL:
            if (reinterpret_cast<HWND>(lp)==at(valueSliderId) && selectedParameter()) {
                const auto& field = *selectedParameter();
                const auto position = SendMessageW(at(valueSliderId),TBM_GETPOS,0,0);
                const auto value = std::min(field.maximum,field.minimum+double(position)*field.step);
                editLegacyTime(field);
                auto& stored = parameterText_.at(size_t(choice(parameterId)));
                if (std::holds_alternative<int GeneratorParams::*>(field.member)) stored = std::to_wstring(std::llround(value));
                else {
                    char buffer[40];
                    const auto encoded = std::to_chars(buffer,buffer+sizeof(buffer),value,std::chars_format::general,10);
                    stored.clear();
                    for (auto ch = buffer; ch != encoded.ptr; ++ch) stored.push_back(wchar_t(*ch));
                }
                suppressed_ = true;
                caption(at(valueId),stored);
                suppressed_ = false;
                const auto action = LOWORD(wp);
                if (action==TB_THUMBTRACK || action==TB_THUMBPOSITION) KillTimer(hwnd_,desktopTimer);
                edited(action!=TB_THUMBTRACK && action!=TB_THUMBPOSITION,1);
            } else if (reinterpret_cast<HWND>(lp)==at(sliderId)) {
                const auto value = SendMessageW(at(sliderId),TBM_GETPOS,0,0);
                suppressed_ = true;
                caption(at(speedId),std::to_wstring(value));
                suppressed_ = false;
                preview_->speed(value);
                edited(LOWORD(wp)!=TB_THUMBTRACK && LOWORD(wp)!=TB_THUMBPOSITION);
            }
            return 0;
        case WM_COMMAND: onCommand(LOWORD(wp),HIWORD(wp)); return 0;
        case WM_MEASUREITEM: {
            auto& measure=*reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            if (measure.CtlType!=ODT_COMBOBOX) break;
            measure.itemHeight=dip(23);
            return TRUE;
        }
        case WM_DRAWITEM: {
            const auto& item=*reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            return item.CtlType==ODT_COMBOBOX ? drawCombo(item) : drawButton(item);
        }
        case WM_ERASEBKGND: {
            RECT r{};
            GetClientRect(hwnd_,&r);
            FillRect(reinterpret_cast<HDC>(wp),&r,dark_ ? background_ : GetSysColorBrush(COLOR_WINDOW));
            return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            const auto dc = BeginPaint(hwnd_,&paint);
            if (dark_) {
                RECT client{};
                GetClientRect(hwnd_,&client);
                paintChrome(dc,client);
            }
            try { paintMap(dc); } catch (...) {}
            EndPaint(hwnd_,&paint);
            return 0;
        }
        case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: {
            const auto dc = reinterpret_cast<HDC>(wp);
            if (!dark_) break;
            const auto child=reinterpret_cast<HWND>(lp);
            const bool field=msg==WM_CTLCOLOREDIT || msg==WM_CTLCOLORLISTBOX;
            const bool bar=child==status_ || child==sceneStatus_;
            const bool metricLabel=std::ranges::find(objectLabels_,child)!=objectLabels_.end();
            const bool info=child==objectName_ || child==objectType_ || child==objectPosition_ ||
                            child==objectSource_ || metricLabel ||
                            std::ranges::find(objectValues_,child)!=objectValues_.end();
            const bool muted=child==status_ || child==sceneStatus_ || child==detail_ || child==objectPosition_ ||
                             child==objectType_ || child==inlineMode_ || child==stellarEpoch_ || child==about_ || metricLabel;
            const bool highlighted=child==focusLabel_ || child==objectSource_ || child==inlineInstant_;
            SetBkMode(dc,field ? OPAQUE : TRANSPARENT);
            SetBkColor(dc,field || info ? surface : bar ? chrome : child==title_ ? rail : background);
            SetTextColor(dc,highlighted ? accent : muted ? secondary : foreground);
            return reinterpret_cast<LRESULT>(field || info ? surface_ : bar ? chrome_ : child==title_ ? rail_ : background_);
        }
        case WM_CLOSE:
            if (dirty_ && !stopping_ && MessageBoxW(hwnd_,L"Ungespeicherten Entwurf verwerfen?",L"PaperEngine",
                MB_OKCANCEL | MB_ICONQUESTION)!=IDOK) return 0;
            if (timeDialog_) DestroyWindow(timeDialog_);
            if (eventWindow_) DestroyWindow(eventWindow_);
            if (siteWindow_) DestroyWindow(siteWindow_);
            WTSUnRegisterSessionNotification(hwnd_);
            connection_.reset();
            loader_.reset();
            preview_.reset();
            DestroyWindow(hwnd_);
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(hwnd_,msg,wp,lp);
    }
    static LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) noexcept {
        auto* self = reinterpret_cast<Manager*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if (msg==WM_NCCREATE) {
            self = static_cast<Manager*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if (self) {
            try { return self->dispatch(msg,wp,lp); }
            catch (...) {
                if (msg==WM_CREATE) return -1;
                try { self->status(L"PaperEngine · "+errorText()); } catch (...) {}
            }
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
};
}
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
    using namespace paper;
    using namespace paper::manager;
    try {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        struct ApartmentScope { ~ApartmentScope() { winrt::uninit_apartment(); } } apartment;
        Handle singleton(CreateMutexW(nullptr,FALSE,L"Local\\PaperEngine.Manager.v1"));
        const auto error = GetLastError();
        winCheck(singleton.value!=nullptr,"manager singleton");
        if (error==ERROR_ALREADY_EXISTS) {
            if (HWND existing = FindWindowW(windowClass,nullptr)) {
                DWORD pid{};
                GetWindowThreadProcessId(existing,&pid);
                AllowSetForegroundWindow(pid);
                PostMessageW(existing,activateMessage,0,0);
            }
            return 0;
        }
        INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES | ICC_DATE_CLASSES};
        winCheck(InitCommonControlsEx(&controls)!=FALSE,"common controls");
        return Manager{}.run(instance,show);
    } catch (...) {
        const auto error = errorText();
        MessageBoxW(nullptr,error.c_str(),L"PaperEngine",MB_OK | MB_ICONERROR);
        return 1;
    }
}
