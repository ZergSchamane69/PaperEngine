#include "config.hpp"
#include "selection_loader.hpp"
#include "rendering/render.hpp"
#include "control/store.hpp"
#include "tray.hpp"
#include "desktop_input.hpp"
#include <shellapi.h>
#include <wtsapi32.h>
#include <winrt/base.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <deque>
#include <fstream>
#include <iomanip>
#include <optional>
#include <sstream>
#include <utility>

namespace paper {
constexpr wchar_t controllerClass[] = L"PaperEngine.Spanning.Controller";
constexpr wchar_t viewClass[] = L"PaperEngine.Spanning.View";
enum Timer : UINT_PTR { health = 1, change, finish };
struct Log {
    std::ofstream file;
    template<typename... T> void line(const T&... parts) {
        SYSTEMTIME t{};
        GetLocalTime(&t);
        file << std::setfill('0') << std::setw(2) << t.wHour << ':' << std::setw(2) << t.wMinute
             << ':' << std::setw(2) << t.wSecond << '.' << std::setw(3) << t.wMilliseconds << ' ';
        (file << ... << parts);
        file << std::endl;
    }
};
class App;
class Window {
public:
    App* owner{};
    HWND hwnd{};
    ~Window() { if (hwnd && IsWindow(hwnd)) DestroyWindow(hwnd); }
    Window() = default;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
};
struct View {
    Monitor monitor;
    Window window;
    Grid grid;
    Scratch scratch;
    std::unique_ptr<Output> output;
    bool active = true;
    bool preview{};
    std::optional<std::uint64_t> drawn;
    bool redraw = true;
    View(const Monitor& m, Rect desktop) : monitor(m), grid(desktop), desktop(desktop) {}
    Rect desktop;
    std::optional<Calibration> projected;
    std::optional<solar::PickingFrame> picking;
};
struct Distribution {
    std::array<uint64_t,5002> buckets{};
    uint64_t count{};
    double sum{}, maximum{};
    void add(double ms) {
        ++buckets[std::min<size_t>(buckets.size()-1,size_t(ms*10+0.5))];
        ++count;
        sum += ms;
        maximum = std::max(maximum,ms);
    }
    double mean() const { return count ? sum/count : 0; }
    double percentile(double q) const {
        uint64_t seen = 0;
        for (size_t i=0; i<buckets.size(); ++i) {
            seen += buckets[i];
            if (seen && seen >= q*count) return i/10.0;
        }
        return 0;
    }
};
struct Stats {
    uint64_t frames{}, presents{}, waits{}, timerWakes{};
    Distribution intervals, render;
    double maxLate{};
    uint64_t prepares{}, tiles{};
    uint64_t sourceSkips{}, cpuChanges{}, healthCalls{};
    double healthMs{},solarStateMs{},skyMs{};
    size_t skyCells{},atlasBytes{},regions{},fieldStars{};
    uint64_t raySamples{},skyReuses{};
    double prepareMs{}, tileMs{}, prepareMax{}, tileMax{};
    void animationTime(bool source, double ms) {
        if (source) { prepareMs += ms; prepareMax = std::max(prepareMax,ms); }
        else { tileMs += ms; tileMax = std::max(tileMax,ms); }
    }
    void reset() {
        frames = presents = waits = timerWakes = prepares = tiles = 0;
        sourceSkips = cpuChanges = healthCalls = 0;
        healthMs = 0;
        prepareMs = tileMs = prepareMax = tileMax = 0;
        solarStateMs=skyMs=0;skyCells=atlasBytes=regions=fieldStars=raySamples=skyReuses=0;
        maxLate = 0;
        for (auto* distribution : {&intervals, &render}) {
            distribution->buckets.fill(0);
            distribution->count = 0;
            distribution->sum = distribution->maximum = 0;
        }
    }
    void report(Log& log, const char* label) const {
        log.line(label," frames=",frames," presents=",presents," intervals=",intervals.count,
                 " mean_ms=",intervals.mean()," p50_ms=",intervals.percentile(.50),
                 " p95_ms=",intervals.percentile(.95)," p99_ms=",intervals.percentile(.99),
                 " max_ms=",intervals.maximum," render_mean_ms=",render.mean(),
                 " render_p95_ms=",render.percentile(.95)," render_p99_ms=",render.percentile(.99),
                 " render_max_ms=",render.maximum," late_max_ms=",maxLate,
                 " waits=",waits," timer_wakes=",timerWakes,
                 " prepares=",prepares," tiles=",tiles," prepare_sum_ms=",prepareMs,
                 " solar_state_ms=",solarStateMs," galactic_ms=",skyMs," sky_cells=",skyCells," sky_reuses=",skyReuses,
                 " raysamples=",raySamples," atlas_bytes=",atlasBytes," regions=",regions," field_stars=",fieldStars," tile_sum_ms=",tileMs," prepare_max_ms=",prepareMax," tile_max_ms=",tileMax,
                 " source_skips=",sourceSkips," tick_cpu_changes=",cpuChanges,
                 " health_calls=",healthCalls," health_ms=",healthMs);
    }
};
class ShellFailure : public std::runtime_error { using std::runtime_error::runtime_error; };
class App {
    const Settings& cfg_;
    Log& log_;
    HINSTANCE instance_;
    Window control_;
    std::unique_ptr<Tray> tray_;
    std::optional<DesktopInput> interaction_;
    std::optional<solar::Navigation> cameraInput_;
    bool cameraTargetRequested_{};
    int selectedBody_=-1;
    bool selectionChanged_{}, hotkeyToggle_{}, interactionLost_{};
    uint64_t cameraRevision_{};
    UINT trayRequested_{};
    std::unique_ptr<Graphics> gpu_;
    std::vector<std::unique_ptr<View>> views_;
    Host host_;
    BuildTimes times_{};
    Handle timer_{CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS)};
    Scheduler scheduler_;
    Source source_;
    ValidatedSpec spec_;
    size_t residentBytes_{};
    std::unique_ptr<SelectionLoader> loader_;
    uint64_t configRequest_{};
    bool applyRequested_{}, configReady_{};
    MonitorCalibration calibration_;
    Theme theme_;
    int fps_;
    PlaybackTime playback_;
    SampleInfo sample_{};
    bool sampleRequested_ = true;
    WorldBox sourceWorld_ = previewWorld;
    Stats stats_, segment_;
    std::optional<Time> previous_;
    std::optional<uint64_t> previousClipFrame_;
    std::optional<DWORD> previousCpu_;
    const char* reason_ = "startup";
    bool debounce_{};
    size_t reused_{};
    UINT shellRestart_ = RegisterWindowMessageW(L"TaskbarCreated");
    bool preview_{}, manualPause_{}, locked_{}, reload_{}, building_{}, quit_{};
    unsigned failures_{};
    Time retryShell_{};
    UINT topologyDelayMs_ = 250;
    std::unique_ptr<control::Server> pipe_;
    std::unique_ptr<Handle> pipeReady_;
    std::wstring identity_;
    uint64_t revision_{}, sequence_{};
    std::array<std::optional<control::Server::Request>,control::pipeSlots> watchers_;
    std::optional<control::Server::Request> pending_;
    std::wstring configJson_, storeRevision_, wallpaper_, wallpaperName_, profile_, lastRequest_, preset_;
    uint64_t topology_{};
    bool loading_{}, stopping_{};
    Time stopAt_{};
    struct ProjectedView {
        size_t index;
        Grid grid;
        Scratch scratch;
        Calibration calibration;
        std::shared_ptr<Output::Placement> placement;
    };
    struct Commit {
        Selection selection;
        std::optional<astro::ObserverSite> site;
        std::vector<ProjectedView> views;
        std::wstring revision, wallpaper, name, profile, request, preset;
        uint64_t topology{};
        double loadMs{};
    };
    std::optional<Commit> commit_;
    std::optional<astro::ObserverSite> site_;
    std::jthread saveWorker_;
    std::atomic<bool> saved_{};
    std::string saveError_;
    struct Outcome { std::wstring id; winrt::hstring request; json::JsonObject result; };
    std::deque<Outcome> outcomes_;
    using Request = control::Server::Request;
    static auto number(double value) { return json::JsonValue::CreateNumberValue(value); }
    static auto string(std::wstring_view value) { return json::JsonValue::CreateStringValue(value); }
    static auto boolean(bool value) { return json::JsonValue::CreateBooleanValue(value); }
    static json::JsonObject response(const Request& request,std::wstring_view type) {
        return control::message(type,request.payload.GetNamedString(L"requestId"));
    }
    json::JsonObject state(const Request& request,std::wstring_view type = L"State") const {
        auto result = response(request,type);
        result.SetNamedValue(L"instanceId",string(identity_));
        result.SetNamedValue(L"configRevision",number(double(revision_)));
        result.SetNamedValue(L"storeRevision",string(storeRevision_));
        result.SetNamedValue(L"lastRequestId",string(lastRequest_));
        result.SetNamedValue(L"wallpaperId",string(wallpaper_));
        result.SetNamedValue(L"presetId",string(preset_));
        result.SetNamedValue(L"name",string(wallpaperName_));
        result.SetNamedValue(L"profileId",string(profile_));
        result.SetNamedValue(L"topologyVersion",number(double(topology_)));
        result.SetNamedValue(L"sessionOnly",boolean(cfg_.explicitConfig || cfg_.preview));
        result.SetNamedValue(L"stateSeq",number(double(sequence_)));
        result.SetNamedValue(L"generatorParameters",boolean(true));
        result.SetNamedValue(L"solarExplorerV1",boolean(true));
        result.SetNamedValue(L"earthNightLightsV1",boolean(true));
        result.SetNamedValue(L"astronomicalTimeV1",boolean(true));
        result.SetNamedValue(L"desktopInteraction",boolean(interaction_ && interaction_->active()));
        result.SetNamedValue(L"desktopHotkeyRegistered",boolean(interaction_ && interaction_->hotkey()));
        result.SetNamedValue(L"cameraRevision",number(double(cameraRevision_)));
        result.SetNamedValue(L"selectedBody",number(selectedBody_));
        if (const auto* explorer=std::get_if<SolarExplorer>(&source_)) {
            const auto day=explorer->currentDay(playback_.mediaAt(activeAt(Clock::now())));
            result.SetNamedValue(L"simulationDayTDB",number(day));
            result.SetNamedValue(L"jplPositions",boolean(solar::orbitSource(day)==solar::OrbitSource::horizons));
        }
        result.SetNamedValue(L"planetV1",boolean(true));
        result.SetNamedValue(L"observerSiteV1",boolean(true));
        result.SetNamedValue(L"mode",string(cfg_.preview ? L"diagnostic" : preview_ ? L"fallback" : L"wallpaper"));
        result.SetNamedValue(L"source",string(winrt::to_hstring(sourceName())));
        result.SetNamedValue(L"fps",number(fps_));
        result.SetNamedValue(L"fpsLocked",boolean(cfg_.overrideFps.has_value()));
        result.SetNamedValue(L"manualPaused",boolean(manualPause_));
        result.SetNamedValue(L"paused",boolean(scheduler_.paused()));
        result.SetNamedValue(L"locked",boolean(locked_));
        auto config = json::JsonObject::Parse(configJson_);
        config.Remove(L"calibration");
        config.Remove(L"budgets");
        result.SetNamedValue(L"config",config);
        return result;
    }
    void publish(std::wstring_view type = L"State") noexcept {
        ++sequence_;
        try { if (tray_) tray_->update(wallpaperName_,manualPause_,scheduler_.paused()); } catch (...) {}
        if (!pipe_) return;
        for (auto& watcher : watchers_) {
            if (!watcher) continue;
            try { pipe_->reply(*watcher,state(*watcher,type)); } catch (...) {}
            watcher.reset();
        }
    }
    json::JsonObject topology(const Request& request) const {
        const auto cursor = exactInt(request.payload.GetNamedNumber(L"cursor",0),0,INT_MAX);
        auto result = response(request,L"Topology");
        result.SetNamedValue(L"topologyVersion",number(double(topology_)));
        if (request.payload.GetNamedNumber(L"topologyVersion",double(topology_))!=double(topology_)) {
            result.SetNamedValue(L"type",string(L"Conflict"));
            return result;
        }
        json::JsonArray rows;
        const size_t next = std::min(views_.size(),size_t(cursor)+8);
        for (size_t i=size_t(cursor); i<next; ++i) {
            const auto& v = *views_[i];
            auto array = [](std::initializer_list<double> parts) {
                json::JsonArray values;
                for (auto part : parts) values.Append(number(part));
                return values;
            };
            json::JsonObject row;
            const auto& r = v.monitor.rect;
            row.SetNamedValue(L"desktop",array({double(r.left),double(r.top),double(r.right),double(r.bottom)}));
            const auto b = Projection{v.desktop,v.projected.value_or(Calibration{})}.sceneBounds();
            row.SetNamedValue(L"world",array({b.first.x,b.first.y,b.last.x,b.last.y}));
            row.SetNamedValue(L"dpi",number(v.monitor.dpi));
            json::JsonArray targets;
            for (const auto& target : v.monitor.targets) {
                json::JsonObject item;
                item.SetNamedValue(L"name",string(target.name));
                item.SetNamedValue(L"path",string(target.path));
                item.SetNamedValue(L"rotation",number(target.rotation));
                item.SetNamedValue(L"preferredWidth",number(target.preferredWidth));
                item.SetNamedValue(L"preferredHeight",number(target.preferredHeight));
                item.SetNamedValue(L"refresh",number(target.denominator ? double(target.numerator)/target.denominator : 0));
                targets.Append(item);
            }
            row.SetNamedValue(L"targets",targets);
            rows.Append(row);
        }
        result.SetNamedValue(L"views",rows);
        result.SetNamedValue(L"next",number(next<views_.size() ? double(next) : -1));
        return result;
    }
    void stopInteraction() noexcept {
        if (!interaction_ || !interaction_->ownsWindows()) return;
        interaction_->stop();
        cameraInput_.reset();
        cameraTargetRequested_=false;
        selectionChanged_ = false;
        selectedBody_ = -1;
        for (auto& view : views_) view->picking.reset();
        publish();
    }
    bool canInteract() const {
        return interaction_ && !preview_ && !locked_ && !manualPause_ && !stopping_ &&
               !building_ && !reload_ && !debounce_ && !pending_ && !loading_ && !commit_ &&
               !applyRequested_ && spec_.type==SourceType::solarExplorer;
    }
    bool desktopForeground(bool fromTray) const {
        const HWND foreground=GetForegroundWindow();
        if (!foreground || !host_.attached()) return false;
        if (foreground==GetShellWindow() || foreground==GetAncestor(host_.icons,GA_ROOT)) return true;
        if (!fromTray) return false;
        if (foreground==control_.hwnd) return true;
        DWORD pid{};
        GetWindowThreadProcessId(foreground,&pid);
        wchar_t name[64]{};
        GetClassNameW(foreground,name,64);
        return pid==host_.explorer && (wcscmp(name,L"Shell_TrayWnd")==0 || wcscmp(name,L"Shell_SecondaryTrayWnd")==0);
    }
    void toggleInteraction(bool fromTray=false) {
        if (interaction_ && interaction_->ownsWindows()) { stopInteraction(); return; }
        if (!canInteract() || !desktopForeground(fromTray)) {
            if (fromTray && tray_) tray_->notice(L"Cosmic Explorer aktivieren, Desktop anzeigen (Win+D) und erneut versuchen.");
            return;
        }
        visibility();
        std::vector<Rect> areas;
        areas.reserve(views_.size());
        for (const auto& view : views_) if (view->active) areas.push_back(view->monitor.work);
        if (!interaction_->start(areas)) {
            log_.line("desktop interaction activation refused");
            if (tray_) tray_->notice(L"Desktop-Interaktion konnte den Eingabefokus nicht übernehmen.");
            return;
        }
        for (auto& view : views_) if (view->active) { view->redraw=true; view->drawn.reset(); }
        publish();
    }
    void pointerInput(PointerEvent event) noexcept {
        if (!interaction_ || !interaction_->active()) return;
        const auto* scene=std::get_if<SolarExplorer>(&source_);
        if (!scene) return;
        const auto& p=spec_.params;
        const auto prior=cameraInput_.value_or(solar::Navigation{galactic::navigationId(p.focusBody,p.satelliteGroup,p.focusSatellite,p.galacticTarget),p.logDistance,p.yaw,p.pitch,p.cameraSpeed});
        auto camera=prior;
        switch (event.action) {
        case PointerAction::wheel:
            if (std::ranges::none_of(views_,[&](const auto& view) {
                const auto work=view->monitor.work;
                return view->active && event.screen.x>=work.left && event.screen.x<work.right &&
                       event.screen.y>=work.top && event.screen.y<work.bottom;
            })) return;
            camera.wheel(event.detents*.5);
            break;
        case PointerAction::drag: camera.drag(event.delta); break;
        case PointerAction::overview:
            camera.target(solar::sun,true,scene->overviewZoom());
            cameraTargetRequested_=true;
            break;
        case PointerAction::select: case PointerAction::focus: {
            int id=-1;
            for (const auto& view : views_) {
                const auto box=view->desktop;
                if (!view->active || !view->picking || event.screen.x<box.left || event.screen.x>=box.right ||
                    event.screen.y<box.top || event.screen.y>=box.bottom) continue;
                const Projection projection{box,view->projected.value_or(Calibration{})};
                id=view->picking->pick(projection.toWorld({event.screen.x-box.left,event.screen.y-box.top}));
                break;
            }
            if (id<0) return;
            selectedBody_=id;
            selectionChanged_=true;
            if (event.action==PointerAction::select) return;
            camera.target(id,false,scene->overviewZoom());
            cameraTargetRequested_=true;
            break;
        }
        }
        if (cameraTargetRequested_ || camera.zoom!=prior.zoom || camera.yaw!=prior.yaw || camera.pitch!=prior.pitch)
            cameraInput_=camera;
    }
    void applyCameraInput() {
        if (const auto camera=std::exchange(cameraInput_,{})) {
            auto params=spec_.params;
            auto config=json::JsonObject::Parse(configJson_);
            const auto animation=config.GetNamedObject(L"animation");
            params.galacticTarget=galactic::isPick(camera->focus) ? camera->focus-galactic::firstPick : 0;
            animation.SetNamedValue(L"galacticTarget",number(params.galacticTarget));
            params.focusSatellite=!params.galacticTarget && camera->focus>=solar::count ? camera->focus-solar::count : 0;
            params.focusBody=params.galacticTarget ? int(solar::sun) : params.focusSatellite ? int(solar::earth) : camera->focus;
            animation.SetNamedValue(L"focusSatellite",number(params.focusSatellite));
            params.logDistance=camera->zoom;
            params.yaw=camera->yaw;
            params.pitch=camera->pitch;
            animation.SetNamedValue(L"focusBody",number(params.focusBody));
            animation.SetNamedValue(L"logDistance",number(params.logDistance));
            animation.SetNamedValue(L"yaw",number(params.yaw));
            animation.SetNamedValue(L"pitch",number(params.pitch));
            if (params.planetObservation) {
                params.planetObservation=0;
                animation.SetNamedValue(L"planetObservation",number(0));
                cameraTargetRequested_=true;
            }
            if (params.siteView && cameraTargetRequested_) {
                params.siteView=0;
                animation.SetNamedValue(L"siteView",number(0));
            }
            auto document=std::wstring(config.Stringify());
            auto& scene=std::get<SolarExplorer>(source_);
            const auto now=playback_.mediaAt(activeAt(Clock::now()));
            if (std::exchange(cameraTargetRequested_,false)) scene.update(params,now);
            else scene.steer(*camera,now);
            spec_.params=std::move(params);
            configJson_=std::move(document);
            sampleRequested_=true;
            cameraRevision_=++revision_;
            selectionChanged_=true;
        }
        if (std::exchange(selectionChanged_,false)) {
            if (selectedBody_>=0) interaction_->caption(winrt::to_hstring(std::get<SolarExplorer>(source_).objectName(selectedBody_)));
            publish();
        }
    }
    void command(Command cmd) {
        switch (cmd) {
        case Command::pause: stopInteraction(); manualPause_ = true; visibility(); publish(); break;
        case Command::resume: manualPause_ = false; visibility(); publish(); break;
        case Command::stop:
            stopInteraction();
            stopping_ = true;
            stopAt_ = Clock::now()+std::chrono::milliseconds(150);
            publish(L"Stopping");
            break;
        case Command::reload: deferRebuild("reload"); break;
        case Command::applyConfig: stopInteraction(); applyRequested_ = true; break;
        case Command::stats: segment_.report(log_,"sample"); segment_.reset(); break;
        default: break;
        }
    }
    void handleTray() {
        const auto event = std::exchange(trayRequested_,0u);
        if (!event || !tray_ || stopping_) return;
        if (event==NIN_SELECT || event==NIN_KEYSELECT || event==WM_LBUTTONUP) {
            control::startSibling(L"PaperEngine.Manager.exe");
        } else if (event==WM_CONTEXTMENU || event==WM_RBUTTONUP) {
            const auto choice=tray_->menu(spec_.type==SourceType::solarExplorer,canInteract(),interaction_ && interaction_->active(),
                                          interaction_ && interaction_->hotkey());
            switch (choice) {
            case TrayAction::open: control::startSibling(L"PaperEngine.Manager.exe"); break;
            case TrayAction::pause: command(manualPause_ ? Command::resume : Command::pause); break;
            case TrayAction::stop: command(Command::stop); break;
            case TrayAction::interact: toggleInteraction(true); break;
            case TrayAction::earth: {
                solar::Navigation camera{};
                camera.returnToEarth();
                selectedBody_=solar::earth;
                cameraInput_=camera;
                cameraTargetRequested_=true;
                applyCameraInput();
                break;
            }
            default: break;
            }
        }
    }
    std::optional<json::JsonObject> dispatch(Request request) try {
        auto fail = [&](std::wstring_view code,std::wstring_view detail) {
            auto result = response(request,L"Rejected");
            result.SetNamedValue(L"code",string(code));
            result.SetNamedValue(L"detail",string(detail));
            return result;
        };
        const auto& input = request.payload;
        const auto id = input.GetNamedString(L"requestId");
        if (id.empty() || id.size()>64) throw std::invalid_argument("invalid requestId");
        if (input.GetNamedNumber(L"v",0)!=1) return fail(L"VersionMismatch",L"Expected protocol 1");
        const auto type = input.GetNamedString(L"type");
        if (type==L"Hello") {
            auto hello = state(request,L"Hello");
            hello.SetNamedValue(L"minor",number(1));
            hello.SetNamedValue(L"maxFrame",number(control::maxFrame));
            return hello;
        }
        if (type==L"GetState") return state(request);
        if (type==L"GetTopology") return topology(request);
        if (type==L"GetStats") {
            auto result = response(request,L"Stats");
            result.SetNamedValue(L"ticks",number(double(stats_.frames)));
            result.SetNamedValue(L"presents",number(double(stats_.presents)));
            result.SetNamedValue(L"waits",number(double(stats_.waits)));
            return result;
        }
        if (type==L"WatchState") {
            if (!request.writer) return fail(L"Denied",L"Only PaperEngine clients can subscribe");
            const auto after = input.GetNamedNumber(L"afterSeq");
            if (after!=double(sequence_) || input.GetNamedString(L"instanceId",L"")!=identity_) return state(request);
            watchers_[request.slot] = std::move(request);
            return {};
        }
        if (!request.writer) return fail(L"Denied",L"Client cannot change the desktop");
        if (type==L"SetPaused") {
            command(input.GetNamedBoolean(L"paused") ? Command::pause : Command::resume);
            return state(request,L"Applied");
        }
        if (type==L"ReloadTopology") { command(Command::reload); return response(request,L"Accepted"); }
        if (type==L"ResetStats") { command(Command::stats); return response(request,L"Accepted"); }
        if (type==L"Shutdown") { command(Command::stop); return response(request,L"Stopping"); }
        if (stopping_) return fail(L"Stopping",L"PaperEngine is shutting down");
        if (type==L"ReloadConfig") {
            if (pending_ || commit_) return fail(L"Busy",L"A configuration change is in progress");
            auto accepted = response(request,L"Accepted");
            if (!input.GetNamedBoolean(L"enqueueOnly",false)) pending_ = std::move(request);
            command(Command::applyConfig);
            return accepted;
        }
        if (type==L"ApplySelection") {
            if (interaction_ && interaction_->active())
                return fail(L"Busy",L"Desktop-Interaktion vor dem Übernehmen beenden.");
            if (cfg_.preview) return fail(L"DiagnosticMode",L"The desktop is running in diagnostics mode");
            for (const auto& prior : outcomes_) {
                if (id!=prior.id) continue;
                if (input.Stringify()==prior.request) return prior.result;
                return fail(L"DuplicateRequest",L"Request ID previously used");
            }
            if (pending_ || commit_ || loading_ || applyRequested_)
                return fail(L"Busy",L"A configuration change is in progress");
            if (input.GetNamedString(L"instanceId",L"")!=identity_ ||
                input.GetNamedNumber(L"baseRevision",-1)!=double(revision_) ||
                input.GetNamedString(L"baseStoreRevision",L"")!=storeRevision_) return state(request,L"Conflict");
            if (!input.GetNamedBoolean(L"generatorParameters",false) &&
                json::JsonObject::Parse(configJson_).GetNamedNumber(L"schemaVersion",1)==2)
                return fail(L"VersionMismatch",L"Diese Auswahl benötigt PaperEngine Manager 0.4.0");
            const auto item = input.GetNamedString(L"wallpaperId",L"");
            if (item.empty() || item.size()>64 || input.GetNamedString(L"name",L"").size()>128)
                return fail(L"InvalidField",L"Invalid wallpaper identity");
            auto accepted = response(request,L"Accepted");
            pending_ = std::move(request);
            command(Command::applyConfig);
            return accepted;
        }
        return fail(L"UnknownOperation",L"Unsupported request");
    } catch (const winrt::hresult_error& error) {
        auto result = response(request,L"Rejected");
        result.SetNamedValue(L"code",string(L"InvalidField"));
        result.SetNamedValue(L"detail",string(error.message()));
        return result;
    } catch (const std::exception& error) {
        auto result = response(request,L"Rejected");
        result.SetNamedValue(L"code",string(L"InvalidField"));
        result.SetNamedValue(L"detail",string(winrt::to_hstring(error.what())));
        return result;
    }
    static LRESULT CALLBACK procedure(HWND h, UINT msg, WPARAM wp, LPARAM lp) noexcept {
        auto* window = reinterpret_cast<Window*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            window = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            window->hwnd = h;
            SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(window));
        }
        if (window) {
            App* a = window->owner;
            if (msg == WM_NCDESTROY) {
                window->hwnd = nullptr;
                SetWindowLongPtrW(h,GWLP_USERDATA,0);
                if (window != &a->control_) a->deferRebuild("window-lost");
            }
            if (msg == WM_CLOSE) {
                if (window == &a->control_) return 0;
                if (a->preview_) a->quit_ = true;
                else DestroyWindow(h);
                return 0;
            }
            if (msg == WM_ENDSESSION && wp) { a->quit_ = true; return 0; }
            if (msg == WM_DISPLAYCHANGE) a->deferRebuild("display");
            if (msg == WM_DPICHANGED) a->deferRebuild("dpi");
            if (msg == WM_SETTINGCHANGE && wp == SPI_SETWORKAREA) a->deferRebuild("work-area");
            if (a->shellRestart_ && msg == a->shellRestart_) {
                if (a->tray_) a->tray_->attach(a->control_.hwnd);
                a->deferRebuild("taskbar-created");
            }
            if (msg == trayMessage && window==&a->control_ && a->tray_) {
                a->trayRequested_ = LOWORD(lp);
                return 0;
            }
            if (window==&a->control_ && msg==WM_HOTKEY && wp==desktopHotkeyId) {
                a->hotkeyToggle_=true;
                return 0;
            }
            if (window==&a->control_ && msg==desktopInputLost) { a->interactionLost_=true; return 0; }
            if (msg == selectionReadyMessage) { a->configReady_ = true; return 0; }
            if (msg == WM_WTSSESSION_CHANGE) {
                if (wp == WTS_SESSION_LOCK || wp == WTS_SESSION_UNLOCK) {
                    a->locked_ = wp == WTS_SESSION_LOCK;
                    if (a->locked_) a->stopInteraction();
                    a->visibility();
                    a->publish();
                }
            }
            if (msg == WM_TIMER && h == a->control_.hwnd) {
                if (wp == finish) a->quit_ = true;
                if (wp == change) { KillTimer(h,change); a->debounce_ = false; a->reload_ = true; }
                if (wp == health) a->check();
                return 0;
            }
            if (msg == WM_ERASEBKGND) return 1;
        }
        return DefWindowProcW(h,msg,wp,lp);
    }
    void deferRebuild(const char* reason) {
        stopInteraction();
        if (building_ || quit_ || debounce_ || !control_.hwnd) return;
        reason_ = reason;
        debounce_ = SetTimer(control_.hwnd,change,250,nullptr) != 0;
        if (!debounce_) reload_ = true;
    }
    void visibility() {
        if (building_) return;
        bool any = false;
        for (auto& v : views_) {
            const bool active = v->window.hwnd && !manualPause_ && !locked_ &&
                                (preview_ ? !IsIconic(v->window.hwnd) : !covered(v->monitor));
            if (active && !v->active) { v->drawn.reset(); v->redraw = true; }
            if (active!=v->active && interaction_ && interaction_->active()) stopInteraction();
            v->active = active;
            any |= active;
        }
        if (scheduler_.paused() != !any) {
            scheduler_.pause(!any,Clock::now());
            previous_.reset();
            if (any) sampleRequested_ = true;
            log_.line("state=",any ? "running" : "paused"," frames=",stats_.frames," presents=",stats_.presents);
            publish();
        }
        if (locked_ || (manualPause_ && (cfg_.preview || !preview_))) KillTimer(control_.hwnd,health);
        else SetTimer(control_.hwnd,health,1000,nullptr);
    }
    void check() {
        if (building_) return;
        const auto start = cfg_.profile ? Clock::now() : Time{};
        if (!preview_) {
            for (const auto& v : views_) if (!host_.valid(v->window.hwnd,v->desktop)) { deferRebuild("host-invalid"); break; }
        } else if (!cfg_.preview && Clock::now() >= retryShell_) {
            retryShell_ = Clock::now() + std::chrono::seconds(15);
            deferRebuild("host-retry");
        }
        visibility();
        if (cfg_.profile) {
            const auto ms = elapsedMs(start);
            for (auto* s : {&stats_, &segment_}) { ++s->healthCalls; s->healthMs += ms; }
        }
    }
    void projectViews() {
        auto* debug = std::get_if<Geometry>(&source_);
        std::vector<CellRect> areas;
        std::optional<WorldBox> map;
        for (auto& view : views_) {
            Calibration calibration;
            // Cloned targets share one native surface. Use the logical map for that surface.
            if (!cfg_.sample1080 && view->monitor.targets.size()==1) {
                const auto found = calibration_.find(view->monitor.targets.front().path);
                if (found != calibration_.end()) calibration = found->second;
            }
            const Projection projection{view->desktop,calibration};
            const bool changed = view->projected != calibration;
            if (changed) {
                view->grid = Grid(projection.enclosingPixels());
                view->scratch.cells.reserve(cellCount(view->grid.cols,view->grid.rows));
                view->output->reserve(view->grid,projection);
                view->projected = calibration;
            }
            if (changed || debug) {
                view->drawn.reset();
                view->redraw = true;
            }
            const auto& grid = view->grid;
            if (debug) areas.push_back(cellBounds(grid));
            const auto box = projection.sceneBounds();
            if (map) map->include(box); else map = box;
            const auto [origin,end] = box;
            log_.line("projection source=",utf8(view->monitor.source)," scale=",calibration.scale,
                      " scaleY=",calibration.verticalScale()," offset=",calibration.offsetX,",",calibration.offsetY," world=",origin.x,",",origin.y,
                      "..",end.x,",",end.y," cells=",grid.firstX,",",grid.firstY," size=",grid.cols,"x",grid.rows);
        }
        if (map) {
            sourceWorld_ = *map;
            if (usesWorldLayout(spec_.type)) {
                setSourceWorld(source_,sourceWorld_);
                sampleRequested_ = true;
                if (scheduler_.paused()) prepareScene(playback_.mediaAt(activeAt(Clock::now())));
                for (auto& view : views_) {
                    view->drawn.reset();
                    view->redraw = true;
                }
            }
            const auto size = map->mapPoint(map->last);
            const auto gridOrigin = map->mapPoint({0,0});
            log_.line("map origin=0,0 size=",size.x,",",size.y," gridOrigin=",gridOrigin.x,",",gridOrigin.y);
            for (const auto& view : views_) {
                const auto box = Projection{view->desktop,*view->projected}.sceneBounds();
                const auto a = map->mapPoint(box.first), b = map->mapPoint(box.last);
                log_.line("map viewport=",utf8(view->monitor.source)," bounds=",a.x,",",a.y,"..",b.x,",",b.y);
            }
        }
        if (debug) debug->setLayout(std::move(areas));
        ++topology_;
    }
    void makeViews(const std::vector<Monitor>& monitors) {
        std::vector<std::unique_ptr<View>> next;
        const bool workspaceFits = std::any_of(monitors.begin(),monitors.end(),[](const Monitor& m) {
            return m.work.width() >= 1920 && m.work.height() >= 1080;
        });
        for (const auto& m : monitors) {
            Rect desktop = m.rect;
            DWORD style = WS_CHILD | WS_CLIPSIBLINGS;
            DWORD ex = WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
            int x = 0, y = 0, w = desktop.width(), h = desktop.height();
            if (preview_) {
                style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
                ex = 0;
                x = m.work.left; y = m.work.top;
                if (cfg_.sample1080) {
                    const auto available = workspaceFits ? m.work : m.rect;
                    if (available.width() < 1920 || available.height() < 1080) continue;
                    w = 1920; h = 1080;
                    desktop = {0,0,w,h};
                } else {
                    double scale = std::min({1.0, m.work.width()*0.48/w, m.work.height()*0.48/h});
                    w = std::max(1,int(w*scale)); h = std::max(1,int(h*scale));
                }
                RECT outer{0,0,w,h};
                winCheck(AdjustWindowRectExForDpi(&outer,style,FALSE,ex,m.dpi),"preview frame");
                w = outer.right-outer.left; h = outer.bottom-outer.top;
            } else if (host_.raised) ex |= WS_EX_LAYERED;
            auto retained = std::find_if(views_.begin(),views_.end(),[&](const auto& v) {
                if (!v || !v->window.hwnd || v->preview != preview_ || v->desktop != desktop ||
                    v->monitor.source != m.source) return false;
                if (!preview_) return host_.valid(v->window.hwnd,desktop);
                return v->monitor.dpi == m.dpi && v->monitor.work == m.work && v->monitor.rect == m.rect;
            });
            if (retained != views_.end()) {
                (*retained)->monitor = m;
                next.push_back(std::move(*retained));
                ++reused_;
                if (cfg_.sample1080) break;
                continue;
            }
            Time windowStart = Clock::now();
            auto v = std::make_unique<View>(m,desktop);
            v->preview = preview_;
            v->window.owner = this;
            HWND hwnd = CreateWindowExW(ex,viewClass,preview_ ? L"PaperEngine " PAPER_VERSION_W L" · Vorschau" : L"PaperEngine ASCII",
                        style,x,y,w,h,preview_ ? nullptr : host_.parent,nullptr,instance_,&v->window);
            if (!hwnd && !preview_) throw ShellFailure("create Explorer child: " + std::to_string(GetLastError()));
            winCheck(hwnd != nullptr,"create view");
            if (preview_) winCheck(SetWindowPos(hwnd,nullptr,0,0,0,0,SWP_SHOWWINDOW | SWP_NOACTIVATE |
                                                 SWP_NOZORDER | SWP_NOMOVE | SWP_NOSIZE),"show preview");
            else {
                try { host_.position(hwnd,desktop); }
                catch (const std::exception& e) { throw ShellFailure(e.what()); }
            }
            RECT area{};
            winCheck(GetClientRect(hwnd,&area),"output size");
            times_.windows += elapsedMs(windowStart);
            v->output = std::make_unique<Output>(*gpu_, hwnd, area.right, area.bottom, !preview_ && host_.raised,times_);
            log_.line("view mode=", preview_ ? "preview" : host_.raised ? "raised" : "classic",
                      " source=",utf8(m.source)," output=",area.right,"x",area.bottom);
            next.push_back(std::move(v));
            if (cfg_.sample1080) break;
        }
        if (next.empty()) throw std::runtime_error("no display fits the requested viewport");
        Time release = Clock::now();
        views_.swap(next);
        next.clear();
        times_.release += elapsedMs(release);
    }
    void rebuild() {
        const Time start = Clock::now();
        times_ = {};
        building_ = true;
        reused_ = 0;
        Time phase = Clock::now();
        std::vector<Monitor> monitors;
        try { monitors = displays(); }
        catch (const std::runtime_error& e) {
            views_.clear();
            ++topology_;
            reason_ = "topology-retry";
            if (topologyDelayMs_ == 250) log_.line("waiting for display topology: ",e.what());
            scheduler_.pause(true,Clock::now());
            previous_.reset();
            building_ = false;
            KillTimer(control_.hwnd,health);
            winCheck(SetTimer(control_.hwnd,change,topologyDelayMs_,nullptr) != 0,"topology retry");
            topologyDelayMs_ = std::min(15000u,topologyDelayMs_*2);
            publish();
            return;
        }
        times_.query = elapsedMs(phase);
        phase = Clock::now();
        topologyDelayMs_ = 250;
        std::vector<Rect> areas;
        for (const auto& m : monitors) {
            areas.push_back(m.rect);
            for (const auto& target : m.targets) log_.line("display=",utf8(m.source)," name=",utf8(target.name),
                " origin=",m.rect.left,",",m.rect.top," size=",m.rect.width(),"x",m.rect.height()," dpi=",m.dpi,
                " refresh=",target.numerator,"/",target.denominator," rotation=",target.rotation," id=",utf8(target.path));
        }
        auto canvas = bounds(areas);
        log_.line("world=",canvas.left,",",canvas.top,"..",canvas.right,",",canvas.bottom);
        times_.topology = elapsedMs(phase);
        if (gpu_ && gpu_->lost()) {
            views_.clear();
            gpu_.reset();
        }
        if (!gpu_) gpu_ = std::make_unique<Graphics>(cfg_.sprites,times_);
        preview_ = cfg_.preview;
        if (!preview_) {
            try {
                phase = Clock::now();
                if (!host_.attached()) {
                    try { host_ = Host::discover(); }
                    catch (const std::exception& e) { throw ShellFailure(e.what()); }
                }
                times_.shell = elapsedMs(phase);
                makeViews(monitors);
            } catch (const ShellFailure& e) {
                log_.line("wallpaper unavailable: ",e.what(),". Opening labelled preview.");
                host_ = {};
                preview_ = true;
                retryShell_ = Clock::now() + std::chrono::seconds(15);
            }
        }
        if (preview_) makeViews(monitors);
        projectViews();
        building_ = false;
        log_.line("ready mode=",preview_ ? "preview" : "wallpaper"," views=",views_.size(),
                  " fps=",fps_," renderer=",cfg_.sprites ? "directxtk" : "directwrite");
        visibility();
        publish();
        log_.line("rebuild total_ms=",elapsedMs(start)," release_ms=",times_.release," query_ms=",times_.query,
                  " topology_ms=",times_.topology," windows_ms=",times_.windows," device_ms=",times_.device,
                  " resources_ms=",times_.resources," shell_ms=",times_.shell," swapchain_ms=",times_.swapchain,
                  " targets_ms=",times_.targets," cause=",reason_," reused=",reused_," views=",views_.size());
    }
    MediaTime activeAt(Time now) const {
        return std::chrono::duration_cast<MediaTime>(scheduler_.activeTime(now));
    }
    std::optional<Time> presentationDue() const {
        if (views_.empty() || scheduler_.paused()) return {};
        if (sampleRequested_ || std::holds_alternative<Continuous>(sample_.next)) return scheduler_.deadline();
        if (auto* at = std::get_if<At>(&sample_.next)) {
            const auto active = playback_.activeAtOrAfter(at->time);
            const auto max = std::chrono::duration_cast<MediaTime>(Clock::duration::max());
            if (active < max) return scheduler_.clipDeadline(scheduler_.atActiveTime(active));
        }
        return {};
    }
    void prepareScene(MediaTime time) {
        const auto start = cfg_.profile ? Clock::now() : Time{};
        auto* explorer=cfg_.profile ? std::get_if<SolarExplorer>(&source_) : nullptr;
        if(explorer) explorer->profilePhases=true;
        sample_ = prepare(source_,time);
        if(explorer) for(auto* s:{&stats_,&segment_}) {
            s->solarStateMs+=explorer->stateMs;s->skyMs+=explorer->galacticMs;
            s->regions=std::max(s->regions,explorer->cachedRegions());s->fieldStars=std::max(s->fieldStars,explorer->visibleFieldStars());
            if(const auto* field=explorer->galaxyField()) {
                const auto& measured=field->stats();
                s->skyCells=std::max(s->skyCells,measured.cells);s->atlasBytes=std::max(s->atlasBytes,measured.atlasBytes);
                if(measured.reused) ++s->skyReuses; else s->raySamples+=measured.raySamples;
            }
        }
        ++stats_.prepares;
        ++segment_.prepares;
        if (cfg_.profile) {
            const auto duration = elapsedMs(start);
            stats_.animationTime(true,duration);
            segment_.animationTime(true,duration);
            if (const auto* clip = std::get_if<Clip>(&source_)) {
                const auto& ends = clip->asset->ends;
                const uint64_t loops = clip->loop ? time / ends.back() : 0;
                // Each source frame spans at least one millisecond.
                const auto ordinal = loops*ends.size()+clip->frame;
                if (previousClipFrame_ && ordinal > *previousClipFrame_) {
                    const auto skipped = ordinal-*previousClipFrame_-1;
                    stats_.sourceSkips += skipped;
                    segment_.sourceSkips += skipped;
                }
                previousClipFrame_ = ordinal;
            }
        }
    }
    void replySelection(json::JsonObject result) {
        if (!pending_) return;
        if (pending_->payload.GetNamedString(L"type")==L"ApplySelection") {
            outcomes_.push_back({std::wstring(pending_->payload.GetNamedString(L"requestId")),
                                 pending_->payload.Stringify(),result});
            if (outcomes_.size()>16) outcomes_.pop_front();
        }
        try { pipe_->reply(*pending_,result); } catch (...) {}
        pending_.reset();
    }
    void rejectSelection(std::string_view reason,std::wstring_view code = L"InvalidField") {
        log_.line("config rejected request=",configRequest_," reason=",reason);
        if (!pending_) return;
        auto result = state(*pending_,code==L"Conflict" ? L"Conflict" : L"Rejected");
        result.SetNamedValue(L"code",string(code));
        result.SetNamedValue(L"detail",string(winrt::to_hstring(reason)));
        replySelection(result);
    }
    std::vector<ProjectedView> preflight(const MonitorCalibration& calibration) {
        std::vector<ProjectedView> prepared;
        for (size_t i=0;i<views_.size();++i) {
            const auto& view = *views_[i];
            Calibration value;
            if (!cfg_.sample1080 && view.monitor.targets.size()==1) {
                if (auto found = calibration.find(view.monitor.targets.front().path); found!=calibration.end())
                    value = found->second;
            }
            if (view.projected == value) continue;
            Projection projection{view.desktop,value};
            Grid grid(projection.enclosingPixels());
            Scratch scratch;
            scratch.cells.reserve(cellCount(grid.cols,grid.rows));
            auto placement = view.output->preparePlacement(grid,projection);
            prepared.push_back({i,grid,std::move(scratch),value,std::move(placement)});
        }
        return prepared;
    }
    void install(Commit completed) {
        const auto now = Clock::now();
        auto& candidate = completed.selection;
        const bool replace = !candidate.sameSource && !candidate.updateInPlace;
        const bool restart = replace && !candidate.preserveMediaTime;
        const bool geometryChange = candidate.calibration != calibration_;
        const bool themeChange = candidate.theme != theme_;
        const auto active = activeAt(now);
        playback_.setSpeed(candidate.speed,active);
        if (replace) {
            previousClipFrame_.reset();
            if (restart) playback_.restart(active);
            source_ = std::move(candidate.source);
            spec_ = std::move(candidate.spec);
            residentBytes_ = candidate.residentBytes;
            if (usesWorldLayout(spec_.type)) setSourceWorld(source_,sourceWorld_);
        } else if (candidate.updateInPlace) {
            residentBytes_ = candidate.residentBytes;
            const auto time = playback_.mediaAt(active);
            updateSource(source_,spec_,std::move(candidate.spec),time);
        }
        const bool siteChange=site_!=completed.site;
        site_=completed.site;
        if (auto* explorer=std::get_if<SolarExplorer>(&source_)) explorer->observerSite(site_);
        if (restart || scheduler_.paused()) prepareScene(playback_.mediaAt(active));
        if (fps_!=candidate.fps) {
            fps_ = candidate.fps;
            scheduler_.setRate(fps_,now);
            previous_.reset();
        }
        calibration_ = std::move(candidate.calibration);
        theme_ = candidate.theme;
        configJson_ = std::move(candidate.configJson);
        cameraRevision_ = 0;
        wallpaper_ = std::move(completed.wallpaper);
        wallpaperName_ = std::move(completed.name);
        profile_ = std::move(completed.profile);
        preset_ = std::move(completed.preset);
        lastRequest_ = std::move(completed.request);
        storeRevision_ = std::move(completed.revision);
        if (geometryChange && completed.topology!=topology_) {
            // The durable selection won. The next normal rebuild projects it onto the new outputs.
            reload_ = true;
            reason_ = "config-current-topology";
        } else {
            for (auto& staged : completed.views) {
                auto& view = *views_[staged.index];
                view.grid = staged.grid;
                view.scratch = std::move(staged.scratch);
                view.output->applyPlacement(std::move(staged.placement));
                view.projected = staged.calibration;
                view.drawn.reset();
                view.redraw = true;
            }
            if (geometryChange || (restart && std::holds_alternative<Geometry>(source_))) projectViews();
        }
        if (replace || themeChange || candidate.updateInPlace || siteChange) {
            for (auto& view : views_) {
                view->drawn.reset();
                view->redraw = true;
            }
        }
        sampleRequested_ = true;
        log_.line("config applied request=",configRequest_," source=",sourceName()," restarted=",restart,
                  " fps=",fps_," resident_bytes=",residentBytes_," load_ms=",completed.loadMs," commit_ms=",elapsedMs(now));
        ++revision_;
        publish();
        if (pending_) {
            auto applied = state(*pending_,L"Applied");
            applied.SetNamedValue(L"restartedSource",boolean(restart));
            replySelection(applied);
        }
    }
    void processSelection() {
        if (commit_ && saved_.exchange(false,std::memory_order_acquire)) {
            saveWorker_.join();
            auto completed = std::move(*commit_);
            commit_.reset();
            if (saveError_.empty()) install(std::move(completed));
            else rejectSelection(saveError_,saveError_=="active storage revision changed" ? L"Conflict" : L"StorageError");
        }
        if (std::exchange(applyRequested_,false)) {
            ++configRequest_;
            try {
                if (!loader_) loader_ = std::make_unique<SelectionLoader>(cfg_,control_.hwnd);
                std::function<std::wstring()> document;
                if (pending_ && pending_->payload.GetNamedString(L"type")==L"ApplySelection") {
                    // Strings are copied into the MTA. WinRT JSON objects stay in their own apartment.
                    document = [request=std::wstring(pending_->payload.Stringify()),current=configJson_,active=wallpaper_]() {
                        auto input = json::JsonObject::Parse(request);
                        auto config = json::JsonObject::Parse(current);
                        const auto item = input.GetNamedString(L"wallpaperId");
                        if (item!=active) {
                            const auto source = control::itemConfig(item);
                            config.SetNamedValue(L"animation",source.GetNamedObject(L"animation"));
                            config.Remove(L"playback");
                            if (source.HasKey(L"playback")) config.SetNamedValue(L"playback",source.GetNamedObject(L"playback"));
                        }
                        if (input.HasKey(L"profileId")) {
                            const auto profile = input.GetNamedString(L"profileId");
                            if (profile==L"windows") config.Remove(L"calibration");
                            else config.SetNamedValue(L"calibration",control::profileCalibration(profile));
                        }
                        control::mergeSettings(config,input.GetNamedObject(L"changes",json::JsonObject{}));
                        control::versionAnimation(config);
                        return std::wstring(config.Stringify());
                    };
                }
                loader_->request(configRequest_,spec_,source_,residentBytes_,std::move(document));
                loading_ = true;
            } catch (const std::exception& error) { rejectSelection(error.what()); }
        }
        if (!std::exchange(configReady_,false) || !loader_) return;
        auto result = loader_->take();
        if (!result || result->id!=configRequest_) return;
        loading_ = false;
        if (!result->selection) { rejectSelection(result->error); return; }
        Commit candidate;
        try {
            candidate.selection = std::move(*result->selection);
            candidate.site=site_;
            candidate.views = preflight(candidate.selection.calibration);
            candidate.topology = topology_;
            candidate.loadMs = result->loadMs;
            candidate.revision = storeRevision_;
            if (pending_) {
                const auto input = pending_->payload;
                candidate.request = input.GetNamedString(L"requestId");
                if (input.GetNamedString(L"type")==L"ApplySelection") {
                    if (input.GetNamedNumber(L"baseRevision",-1)!=double(revision_)) {
                        rejectSelection("active configuration changed",L"Conflict");
                        return;
                    }
                    candidate.wallpaper = input.GetNamedString(L"wallpaperId");
                    candidate.name = input.GetNamedString(L"name",candidate.wallpaper);
                    candidate.profile = input.GetNamedString(L"profileId",profile_);
                    candidate.preset = input.GetNamedString(L"presetId",input.HasKey(L"profileId") ? winrt::hstring(preset_) : winrt::hstring{});
                    if (input.HasKey(L"observer")) {
                        const auto value=input.GetNamedObject(L"observer");
                        candidate.site.reset();
                        if (value.HasKey(L"latitude") || value.HasKey(L"longitude")) {
                            const astro::ObserverSite site{value.GetNamedNumber(L"latitude"),value.GetNamedNumber(L"longitude")};
                            if (!astro::validSite(site)) { rejectSelection("invalid observer coordinates"); return; }
                            candidate.site=site;
                        }
                    }
                }
            }
            if (candidate.profile.empty())
                candidate.profile = candidate.selection.calibration.empty() ? L"windows" : L"custom";
            if (const auto* desc = generator(candidate.selection.spec.type)) {
                if (candidate.name.empty()) candidate.name = desc->title;
                if (candidate.wallpaper.empty()) candidate.wallpaper = desc->wallpaper;
            }
            if (candidate.name.empty())
                candidate.name = candidate.selection.spec.type==SourceType::clip ?
                    candidate.selection.spec.file.filename().wstring() :
                    candidate.selection.spec.type==SourceType::torus ? L"Torus" :
                    candidate.selection.spec.type==SourceType::geometry ? L"Geometriediagnose" :
                    candidate.selection.spec.type==SourceType::diagnosticMap ? L"ASCII-Diagnosekarte" : L"Welle";
            if (!cfg_.preview && !cfg_.explicitConfig) {
                candidate.revision = control::uuid();
                const auto root = control::storeRoot();
                control::SavedSelection data{candidate.revision,candidate.wallpaper,candidate.name,candidate.profile,
                                             candidate.request,candidate.preset};
                auto document = candidate.selection.configJson;
                auto expected = storeRevision_;
                saveError_.clear();
                commit_ = std::move(candidate);
                saveWorker_ = std::jthread([this,root,doc=std::move(document),data=std::move(data),
                                           expected=std::move(expected),window=control_.hwnd]() mutable {
                    std::string error;
                    try {
                        winrt::init_apartment(winrt::apartment_type::multi_threaded);
                        struct Scope { ~Scope() { winrt::uninit_apartment(); } } scope;
                        data.config = json::JsonObject::Parse(doc);
#ifdef PAPER_PORTABLE
                        if (data.wallpaper==L"builtin.segel")
                            data.config.GetNamedObject(L"animation").SetNamedValue(
                                L"file",json::JsonValue::CreateStringValue(L"segel.json"));
#endif
                        control::saveActive(root,data,expected);
                    } catch (const std::exception& e) { error = e.what(); }
                    catch (const winrt::hresult_error& e) { error = winrt::to_string(e.message()); }
                    data.config = nullptr;
                    saveError_ = std::move(error);
                    saved_.store(true,std::memory_order_release);
                    PostMessageW(window,selectionReadyMessage,0,0);
                });
                return;
            }
        } catch (const std::exception& error) {
            commit_.reset();
            rejectSelection(error.what());
            return;
        } catch (const winrt::hresult_error& error) {
            commit_.reset();
            rejectSelection(winrt::to_string(error.message()));
            return;
        }
        install(std::move(candidate));
    }
    const char* sourceName() const {
        switch (spec_.type) {
            case SourceType::geometry: return "geometry";
            case SourceType::diagnosticMap: return "diagnostic_map";
            case SourceType::wave: return "wave";
            case SourceType::torus: return "torus";
            case SourceType::clip: return "clip";
            case SourceType::starfield: return "starfield";
            case SourceType::particleFlow: return "particle_flow";
            case SourceType::vortex: return "vortex";
            case SourceType::solarExplorer: return "solar_explorer";
            case SourceType::planet: return "planet";
        }
        return "unknown";
    }
    bool draw(View& v) {
        v.redraw = false;
        if (v.drawn == sample_.visualId) return false;
        const auto start = cfg_.profile ? Clock::now() : Time{};
        const auto tile = readTile(source_,v.grid,v.scratch);
        ++stats_.tiles;
        ++segment_.tiles;
        if (cfg_.profile) {
            const auto duration = elapsedMs(start);
            stats_.animationTime(false,duration);
            segment_.animationTime(false,duration);
        }
        const bool shown = v.output->draw(v.grid,tile,theme_);
        if (shown) {
            v.drawn = sample_.visualId;
            if (interaction_ && interaction_->active())
                if (const auto* scene=std::get_if<SolarExplorer>(&source_)) v.picking=scene->picking();
        }
        return shown;
    }
    void registerClass(const wchar_t* name) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = procedure;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr,IDC_ARROW);
        wc.lpszClassName = name;
        winCheck(RegisterClassW(&wc) != 0,"register class");
    }
public:
    App(const Settings& cfg, Log& log, HINSTANCE instance, Selection initial,
        const std::optional<control::SavedSelection>& saved, std::wstring baselineRevision) :
        cfg_(cfg), log_(log), instance_(instance), scheduler_(initial.fps,Clock::now()),
        source_(std::move(initial.source)), spec_(std::move(initial.spec)), residentBytes_(initial.residentBytes),
        calibration_(std::move(initial.calibration)), theme_(initial.theme), fps_(initial.fps) {
        playback_.setSpeed(initial.speed,{});
        if (!cfg_.explicitConfig) {
            site_=control::readObserverSite(control::storeRoot());
            if (auto* explorer=std::get_if<SolarExplorer>(&source_)) explorer->observerSite(site_);
        }
        configJson_ = std::move(initial.configJson);
        storeRevision_ = std::move(baselineRevision);
        if (saved) {
            wallpaper_ = saved->wallpaper;
            wallpaperName_ = saved->name;
            profile_ = saved->profile;
            lastRequest_ = saved->request;
            preset_ = saved->preset;
        } else {
            wallpaper_ = spec_.type==SourceType::wave ? L"builtin.wave" :
                spec_.type==SourceType::torus ? L"builtin.torus" : L"";
            wallpaperName_ = spec_.type==SourceType::clip ? spec_.file.filename().wstring() :
                spec_.type==SourceType::torus ? L"Torus" : spec_.type==SourceType::geometry ? L"Geometriediagnose" :
                spec_.type==SourceType::diagnosticMap ? L"ASCII-Diagnosekarte" : L"Welle";
            if (const auto* desc = generator(spec_.type)) {
                wallpaper_ = desc->wallpaper;
                wallpaperName_ = desc->title;
            }
            profile_ = calibration_.empty() ? L"windows" : L"custom";
        }
    }
    ~App() {
        quit_ = building_ = true;
        interaction_.reset();
        if (saveWorker_.joinable()) saveWorker_.join();
        loader_.reset();
        if (control_.hwnd) {
            WTSUnRegisterSessionNotification(control_.hwnd);
        }
        views_.clear();
        gpu_.reset();
        tray_.reset();
        if (control_.hwnd) DestroyWindow(control_.hwnd);
        stats_.report(log_,"shutdown");
    }
    int run() {
        winCheck(timer_.value != nullptr,"frame timer");
        registerClass(controllerClass); registerClass(viewClass);
        control_.owner = this;
        control_.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW,controllerClass,L"PaperEngine Controller",
                                        WS_POPUP,0,0,0,0,nullptr,nullptr,instance_,&control_);
        winCheck(control_.hwnd != nullptr,"create controller");
        if (!cfg_.preview) {
            tray_ = std::make_unique<Tray>();
            tray_->attach(control_.hwnd);
            try {
                interaction_.emplace();
                interaction_->setup(control_.hwnd,instance_,cfg_.interactionKey,[this](auto event) { pointerInput(event); });
                if (cfg_.interactionKey && !interaction_->hotkey()) log_.line("desktop hotkey unavailable error=",GetLastError());
            } catch (const std::exception& error) {
                log_.line("desktop interaction unavailable: ",error.what());
                interaction_.reset();
            }
        }
        if (!WTSRegisterSessionNotification(control_.hwnd,NOTIFY_FOR_THIS_SESSION))
            log_.line("session notifications unavailable error=",GetLastError());
        identity_ = control::uuid();
        try {
            pipe_ = std::make_unique<control::Server>();
            pipeReady_ = std::make_unique<Handle>(control::readyEvent());
            if (pipeReady_->value) SetEvent(pipeReady_->value);
        }
        catch (const std::exception& e) { log_.line("control unavailable: ",e.what()); }
        if (cfg_.seconds) winCheck(SetTimer(control_.hwnd,finish,cfg_.seconds*1000,nullptr) != 0,"duration timer");
        prepareScene({});
        log_.line("animation source=",sourceName()," resident_bytes=",residentBytes_);
        reload_ = true;
        while (!quit_) {
            MSG msg;
            while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                if (msg.message == WM_QUIT) quit_ = true;
                TranslateMessage(&msg); DispatchMessageW(&msg);
            }
            if (quit_) break;
            try {
                applyCameraInput();
                if (std::exchange(interactionLost_,false)) stopInteraction();
                if (std::exchange(hotkeyToggle_,false)) toggleInteraction();
                processSelection();
                handleTray();
                if (stopping_ && !commit_ && !loading_ && Clock::now()>=stopAt_) break;
                if (reload_) { reload_ = false; rebuild(); }
                const auto now = Clock::now();
                const auto due = presentationDue();
                const bool tick = due && now >= *due && scheduler_.consume(now);
                if (tick) {
                    if (cfg_.profile) {
                        PROCESSOR_NUMBER cpu{};
                        GetCurrentProcessorNumberEx(&cpu);
                        const DWORD id = (DWORD(cpu.Group)<<16) | cpu.Number;
                        if (previousCpu_ && *previousCpu_ != id) {
                            ++stats_.cpuChanges;
                            ++segment_.cpuChanges;
                        }
                        previousCpu_ = id;
                    }
                    prepareScene(playback_.mediaAt(activeAt(now)));
                    sampleRequested_ = false;
                }
                uint64_t presents = 0;
                for (auto& v : views_) {
                    if (!v->window.hwnd || locked_ || (!v->active && !manualPause_)) continue;
                    if (tick || v->redraw) presents += draw(*v);
                }
                stats_.presents += presents;
                segment_.presents += presents;
                if (tick) {
                    const double render = elapsedMs(now);
                    const double late = std::chrono::duration<double,std::milli>(now-*due).count();
                    for (auto* s : {&stats_, &segment_}) {
                        if (previous_) s->intervals.add(std::chrono::duration<double,std::milli>(now-*previous_).count());
                        ++s->frames;
                        s->render.add(render);
                        s->maxLate = std::max(s->maxLate,late);
                    }
                    previous_ = now;
                    failures_ = 0;
                }
            } catch (const std::exception& e) {
                log_.line("runtime error: ",e.what());
                stopInteraction();
                if (++failures_ >= 3) throw;
                building_ = true;
                views_.clear();
                ++topology_;
                gpu_.reset();
                building_ = false;
                deferRebuild("render-retry");
            }
            HANDLE wait[1+control::pipeSlots]{};
            DWORD handles = 0;
            if (const auto target = presentationDue()) {
                LARGE_INTEGER due;
                const auto remaining = *target-Clock::now();
                const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(remaining).count();
                due.QuadPart = -std::max<int64_t>(1,ns / 100);
                winCheck(SetWaitableTimer(timer_.value,&due,0,nullptr,nullptr,FALSE),"arm frame timer");
                wait[handles++] = timer_.value;
            } else CancelWaitableTimer(timer_.value);
            const DWORD frameHandles = handles;
            if (pipe_) handles += pipe_->handles(wait+handles);
            DWORD delay = pipe_ ? pipe_->timeout() : INFINITE;
            if (stopping_ && !commit_ && !loading_)
                delay = std::min(delay,DWORD(std::max<int64_t>(0,std::chrono::ceil<std::chrono::milliseconds>(stopAt_-Clock::now()).count())));
            const DWORD wake = MsgWaitForMultipleObjectsEx(handles,wait,delay,
                QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            winCheck(wake != WAIT_FAILED,"frame/message wait");
            if (pipe_ && (wake==WAIT_TIMEOUT || (wake>=WAIT_OBJECT_0+frameHandles && wake<WAIT_OBJECT_0+handles)))
                pipe_->pump([this](Request request) { return dispatch(std::move(request)); });
            for (auto* s : {&stats_, &segment_}) {
                ++s->waits;
                if (frameHandles && wake == WAIT_OBJECT_0) ++s->timerWakes;
            }
        }
        return 0;
    }
};
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int) {
    using namespace paper;
    Log log;
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        winCheck(AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(),DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2),
                 "per-monitor DPI awareness");
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        struct ApartmentScope { ~ApartmentScope() { winrt::uninit_apartment(); } } apartment;
        int argc{};
        auto argv = CommandLineToArgvW(GetCommandLineW(),&argc);
        winCheck(argv != nullptr,"command line");
        const std::unique_ptr<void, decltype(&LocalFree)> freeArgs(argv,LocalFree);
#ifdef PAPER_PORTABLE
        if (argc==1) {
            if (control::startSibling(L"PaperEngine.Manager.exe")) return 0;
            MessageBoxW(nullptr,L"PaperEngine.Manager.exe fehlt oder kann nicht gestartet werden. Bitte das ZIP vollständig entpacken.",
                        L"PaperEngine",MB_OK | MB_ICONERROR);
            return 1;
        }
#endif
        Settings cfg = settings(argc,argv);
        if (cfg.command != Command::run) {
            const wchar_t* operation = L"SetPaused";
            switch (cfg.command) {
            case Command::stop: operation = L"Shutdown"; break;
            case Command::reload: operation = L"ReloadTopology"; break;
            case Command::stats: operation = L"ResetStats"; break;
            case Command::applyConfig: operation = L"ReloadConfig"; break;
            default: break;
            }
            try {
                control::Client client;
                auto request = control::message(operation,control::uuid());
                request.SetNamedValue(L"paused",json::JsonValue::CreateBooleanValue(cfg.command==Command::pause));
                request.SetNamedValue(L"enqueueOnly",json::JsonValue::CreateBooleanValue(true));
                client.send(request);
                return client.receive().GetNamedString(L"type")==L"Rejected" ? 1 : 0;
            } catch (...) { return 2; }
        }
        Handle mutex(CreateMutexW(nullptr,FALSE,L"Local\\PaperEngine.Spanning.v0"));
        if (GetLastError() == ERROR_ALREADY_EXISTS) return 3;
        winCheck(mutex.value != nullptr,"singleton");
        log.file.open(cfg.log,std::ios::app);
        if (!log.file) {
            const auto root = control::storeRoot();
            std::filesystem::create_directories(root);
            log.file.clear();
            log.file.open(root/L"paperengine.log",std::ios::app);
        }
        if (!log.file) throw std::runtime_error("cannot open log");
        log.line("start version=",PAPER_VERSION," pid=",GetCurrentProcessId());
        std::optional<control::SavedSelection> saved;
        std::wstring baselineRevision;
        std::optional<Selection> selection;
        if (!cfg.explicitConfig && !cfg.preview) {
            const auto root = control::storeRoot();
            saved = control::readActive(root);
            if (saved) {
                baselineRevision = saved->revision;
                auto attempt = [&] {
                    try {
                        auto managed = cfg;
                        managed.configJson = saved->config.Stringify();
                        selection = loadSelection(managed);
                    } catch (const std::exception& error) {
                        log.line("saved configuration rejected: ",error.what());
                    }
                };
                attempt();
                if (!selection) {
                    saved = control::readBackup(root);
                    if (saved && saved->revision!=baselineRevision) attempt();
                }
                if (!selection) {
                    saved.reset();
                }
            }
        }
        if (!selection) {
            try { selection = loadSelection(cfg); }
            catch (const std::exception& error) {
                if (cfg.explicitConfig) throw;
                log.line("legacy configuration rejected: ",error.what());
                auto defaults = cfg;
                defaults.configJson = L"{}";
                selection = loadSelection(defaults);
            }
        }
        auto app = std::make_unique<App>(cfg,log,instance,std::move(*selection),saved,std::move(baselineRevision));
        return app->run();
#ifdef PAPER_PORTABLE
    } catch (const GraphicsInitializationError& e) {
        log.line("graphics unavailable: ",e.what());
        MessageBoxW(nullptr,graphicsHelp,L"PaperEngine",MB_OK | MB_ICONERROR);
        return 1;
#endif
    } catch (const std::exception& e) {
        if (!log.file.is_open()) log.file.open(executableDir()/"paperengine.log",std::ios::app);
        log.line("fatal: ",e.what());
        return 1;
    }
}
