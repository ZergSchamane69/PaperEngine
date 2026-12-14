#include "library.hpp"
#include "engine/clip.hpp"
#include "runtime/config.hpp"
#include <shobjidl.h>
#include <algorithm>
#include <array>

namespace paper::manager {
namespace {
constexpr size_t clipLimit = size_t{8}*1024*1024, residentLimit = size_t{32}*1024*1024;
auto string(std::wstring_view value) { return json::JsonValue::CreateStringValue(value); }
auto number(double value) { return json::JsonValue::CreateNumberValue(value); }
json::JsonObject preferences(const std::filesystem::path& root) try {
    const auto path = root/L"library-settings.json";
    return control::isPlainFile(path) ? readJson(path,control::maxFrame) : json::JsonObject{};
} catch (...) { return {}; }
json::JsonObject favoriteSettings(const json::JsonObject& settings) {
    // GetNamedObject's default only covers missing keys, not a wrong JSON type.
    if (!settings.HasKey(L"favorites")) return {};
    const auto value = settings.GetNamedValue(L"favorites");
    if (value.ValueType() != json::JsonValueType::Object) return {};
    return settings.GetNamedObject(L"favorites");
}
void scan(const std::filesystem::path& folder,const auto& read) {
    if (!control::isPlainFile(folder,true)) return;
    std::error_code error;
    for (std::filesystem::directory_iterator it(folder,error),end; !error && it!=end; it.increment(error))
        read(it->path());
}
struct BuiltinPreset {
    std::wstring_view id, source, title, description, overrides;
};
constexpr BuiltinPreset starterPresets[]{
    {L"preset.galactic.neighborhood",L"builtin.solar_explorer",L"Solar Neighborhood",L"Die Sonne und ihre nächsten stellaren Nachbarn.",
        LR"({"animation":{"galacticTarget":1,"focusBody":0,"logDistance":14.425,"yaw":28,"pitch":21,"daysPerSecond":0,"bodyLabels":true,"orbitLines":false}})"},
    {L"preset.galactic.interior",L"builtin.solar_explorer",L"Inside the Milky Way",L"Blick aus der Sonnenumgebung entlang der galaktischen Scheibe.",
        LR"({"animation":{"galacticTarget":2,"focusBody":0,"logDistance":15.2,"yaw":176,"pitch":5,"daysPerSecond":0,"bodyLabels":true,"orbitLines":false}})"},
    {L"preset.galactic.milky-way",L"builtin.solar_explorer",L"Milky Way Overview",L"Balken, Sternwolken und Staub der Milchstraße in Schrägansicht.",
        LR"({"animation":{"galacticTarget":3,"focusBody":0,"logDistance":18.02,"yaw":-47,"pitch":29,"daysPerSecond":0,"bodyLabels":true,"orbitLines":false}})"},
    {L"preset.galactic.local-group",L"builtin.solar_explorer",L"Local Group",L"Milchstraße, Andromeda und Triangulum im gemeinsamen Raum.",
        LR"({"animation":{"galacticTarget":4,"focusBody":0,"logDistance":19.5,"yaw":52,"pitch":59,"daysPerSecond":0,"bodyLabels":true,"orbitLines":false}})"},
    {L"preset.galactic.andromeda",L"builtin.solar_explorer",L"Andromeda",L"Der helle Bulge und die geneigte Scheibe von M31.",
        LR"({"animation":{"galacticTarget":5,"focusBody":0,"logDistance":18.19,"yaw":-23,"pitch":33,"daysPerSecond":0,"bodyLabels":true,"orbitLines":false}})"},
    {L"preset.starfield.quiet",L"builtin.starfield",L"Sternenfeld · Blaupause",L"Ruhige, kühle Tiefe mit kleinen Sternen.",
        LR"({"animation":{"count":360,"depth":3,"perspective":0.85,"brightness":0.8,"ramp":" .:+*"},"playback":{"speedPermille":460},"palette":{"foreground":"#B3CEFF","background":"#070D20"}})"},
    {L"preset.starfield.fast",L"builtin.starfield",L"Sternenfeld · Lichtflug",L"Schneller Flug mit hellen Sternspitzen und Seitendrift.",
        LR"({"animation":{"count":1150,"depth":8,"perspective":1.65,"direction":2,"brightness":1.65,"ramp":" .:-=+*#@"},"playback":{"speedPermille":2450},"palette":{"foreground":"#E4F6FF","background":"#100D22"}})"},
    {L"preset.flow.quiet",L"builtin.particle_flow",L"Strömung · Morgendunst",L"Kurze, weiche Spuren mit langsamer Drift.",
        LR"({"animation":{"count":160,"trails":3,"lifetime":7,"turbulence":0.55,"flowStrength":0.6,"brightness":0.82,"ramp":" .,:;+"},"playback":{"speedPermille":640},"palette":{"foreground":"#A2DFCF","background":"#081719"}})"},
    {L"preset.flow.fast",L"builtin.particle_flow",L"Strömung · Ionenstrom",L"Verwirbelte, längere Spuren in hellem Violett.",
        LR"({"animation":{"count":430,"trails":9,"lifetime":3.5,"turbulence":2.3,"flowStrength":1.5,"brightness":1.3,"ramp":" .:-=+*#%@"},"playback":{"speedPermille":1650},"palette":{"foreground":"#E5A7FF","background":"#1A0B26"}})"},
    {L"preset.vortex.quiet",L"builtin.vortex",L"Vortex · Abendring",L"Schmaler bernsteinfarbener Ring mit sanfter Bewegung.",
        LR"({"animation":{"radius":0.34,"rotation":0.20,"distortion":0.2,"ringDensity":0.65,"brightness":0.84,"ramp":" .,:;=+"},"palette":{"foreground":"#FFD18B","background":"#160C12"}})"},
    {L"preset.vortex.fast",L"builtin.vortex",L"Vortex · Glutkern",L"Breite, helle Spiralarme um einen dunklen Kern.",
        LR"({"animation":{"radius":0.48,"rotation":1.5,"distortion":1.35,"ringDensity":1.5,"brightness":1.75,"ramp":" .:-=+*#%@"},"palette":{"foreground":"#FF985A","background":"#210C17"}})"},
    {L"preset.vortex.ominous",L"builtin.vortex",L"Vortex · Ominous Core",L"Langsame, kupferrote Materie um einen fast schwarzen Schatten.",
        LR"({"animation":{"radius":0.47,"rotation":0.19,"distortion":0.44,"ringDensity":0.90,"brightness":1.03,"turbulence":0.55,"lensingStrength":0.93,"ramp":" ..,:;~-+=x%#@"},"palette":{"foreground":"#D98549","background":"#070406"}})"},
    {L"preset.vortex.fury",L"builtin.vortex",L"Vortex · Accretion Fury",L"Heiße, schnell gescherte Filamente mit einer hellen Vorderkante.",
        LR"({"animation":{"radius":0.52,"rotation":0.75,"distortion":1.3,"ringDensity":1.31,"brightness":1.49,"turbulence":1.72,"lensingStrength":0.85,"ramp":" .,:;~=+*x%#@@"},"palette":{"foreground":"#FF9F50","background":"#0A0404"}})"},
    {L"preset.vortex.horizon",L"builtin.vortex",L"Vortex · Event Horizon",L"Blassgoldene Doppelbögen über dem Schatten, mit gedämpfter Scheibe.",
        LR"({"animation":{"radius":0.43,"rotation":0.34,"distortion":0.27,"ringDensity":0.58,"brightness":1.15,"turbulence":0.37,"lensingStrength":1.8,"ramp":"  .,:;~-=*x%#@"},"palette":{"foreground":"#F9C989","background":"#050407"}})"},
    {L"preset.planet.bluehour",L"builtin.planet",L"Planet · Blaue Stunde",L"Kühle Tagseite mit Ozeanen, Kontinenten und Wolken.",
        LR"({"animation":{"cameraDistance":4.35,"framingX":0.455,"lightAzimuth":-45,"ambient":0.085},"palette":{"foreground":"#ABD8E7","background":"#060A12"}})"},
    {L"preset.planet.crescent",L"builtin.planet",L"Planet · Nachtpassage",L"Eine schmale beleuchtete Sichel vor fernen Sternen.",
        LR"({"animation":{"cameraDistance":4.25,"cameraFov":46,"framingX":0.715,"lightAzimuth":108,"lightElevation":8,"ambient":0.07,"orbitSpeed":0.022,"starCount":1536},"palette":{"foreground":"#E8D7A7","background":"#090910"}})"},
    {L"preset.solar.mercury.visual",L"builtin.solar_explorer",L"Mercury – Cratered World",L"Messengers Karte zeigt Krater und helle Auswurfdecken.",
        LR"({"animation":{"focusBody":1,"logDistance":3.81865,"yaw":-112.351,"pitch":24.656,"epochDay":114.4,"daysPerSecond":0.00085,"orbitLines":false,"bodyLabels":false},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.solar.venus.visual",L"builtin.solar_explorer",L"Venus – Cloud Veil",L"Eine Phase mit geschlossener, cremefarbener Wolkendecke.",
        LR"({"animation":{"focusBody":2,"logDistance":4.21325,"yaw":167.326,"pitch":7.169,"epochDay":0,"daysPerSecond":0.00085,"orbitLines":false,"bodyLabels":false},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.solar.earth.visual",L"builtin.solar_explorer",L"Earth – Blue Marble (Cosmic Explorer)",L"Die Erde im Tageslicht des simulierten Sonnensystems.",
        LR"({"animation":{"focusBody":3,"logDistance":4.23557,"yaw":18.14,"pitch":53.659,"epochDay":0.9833333,"daysPerSecond":0.00085,"orbitLines":false,"bodyLabels":false},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.solar.mars.visual",L"builtin.solar_explorer",L"Mars – Red Planet",L"Staub, dunkle Albedoregionen und Polkappen aus der Nähe.",
        LR"({"animation":{"focusBody":5,"logDistance":3.9615,"yaw":-87.803,"pitch":41.246,"epochDay":0.7228,"daysPerSecond":0.00085,"orbitLines":false,"bodyLabels":false},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.solar.jupiter.visual",L"builtin.solar_explorer",L"Jupiter – Great Red Spot",L"Wolkenbänder und der Große Rote Fleck im südlichen Gürtel.",
        LR"({"animation":{"focusBody":6,"logDistance":5.27591,"yaw":-53.838,"pitch":-14.89,"epochDay":0.3368833,"daysPerSecond":0.00085,"orbitLines":false,"bodyLabels":false},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.solar.saturn.visual",L"builtin.solar_explorer",L"Saturn – Ringed Giant",L"Sonnenlicht auf den Ringen mit Cassini-Teilung und Schatten.",
        LR"({"animation":{"focusBody":7,"logDistance":5.49756,"yaw":-160.443,"pitch":17.497,"epochDay":6390,"daysPerSecond":0.00085,"orbitLines":false,"bodyLabels":false},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.solar.uranus.visual",L"builtin.solar_explorer",L"Uranus – Ice Giant",L"Die helle eisblaue Atmosphäre und der gekippte Pol.",
        LR"({"animation":{"focusBody":8,"logDistance":4.83555,"yaw":-114.7,"pitch":-29.673,"epochDay":0,"daysPerSecond":0.00085,"orbitLines":false,"bodyLabels":false},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.solar.neptune.visual",L"builtin.solar_explorer",L"Neptune – Deep Blue",L"Blaue Bänder mit dezenten Wolkenstrukturen.",
        LR"({"animation":{"focusBody":9,"logDistance":4.82269,"yaw":-113.524,"pitch":15.617,"epochDay":0,"daysPerSecond":0.00085,"orbitLines":false,"bodyLabels":false},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.solar.moon.visual",L"builtin.solar_explorer",L"Moon – Lunar Maria",L"Graue Hochländer und die dunklen Mondmeere.",
        LR"({"animation":{"focusBody":4,"logDistance":3.67126,"yaw":46.088,"pitch":27.318,"epochDay":4,"daysPerSecond":0.00085,"orbitLines":false,"bodyLabels":false},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.solar.sun.visual",L"builtin.solar_explorer",L"Sun – Photosphere",L"Eine selbstleuchtende Sonne mit Granulation und Randabdunklung.",
        LR"({"animation":{"focusBody":0,"logDistance":6.27379,"yaw":60.255,"pitch":31.806,"epochDay":0,"daysPerSecond":0.00085,"orbitLines":false,"bodyLabels":false},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.solar.earth.city-lights",L"builtin.solar_explorer",L"Earth – City Lights",L"Europas Städte nach Sonnenuntergang, mit bewegten Wolken und der Sonne des Cosmic Explorer.",
        LR"({"animation":{"focusBody":3,"logDistance":4.20,"yaw":137,"pitch":33,"epochDay":0.29,"daysPerSecond":0.001,"orbitLines":false,"bodyLabels":false,"nightLights":true,"nightLightIntensity":1.35,"twilightDegrees":12,"cloudOcclusion":0.7,"atmosphere":0.15},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.solar.eclipse2024",L"builtin.solar_explorer",L"Sonnenfinsternis · 8. April 2024",
        L"Erde und Mond um 18:17 UTC. Geometrischer Schatten nahe dem Finsternismaximum.",
        LR"({"animation":{"focusBody":3,"logDistance":4.60,"yaw":107,"pitch":8,"epochDay":8864.262835,"daysPerSecond":0,"orbitLines":false,"bodyLabels":false}})"},
    {L"preset.planet.earth.daylight",L"builtin.planet",L"Earth – Daylight",L"Europa und Afrika im Tageslicht, mit blauen Ozeanen und weißen Wolken.",
        LR"({"animation":{"earthSurface":true,"earthLongitude":13,"rotation":0.028,"orbitSpeed":0,"cameraDistance":4.35,"framingX":0.455,"lightAzimuth":-24,"lightElevation":21,"surfaceDetail":0.85,"atmosphere":0.12},"palette":{"foreground":"#C7DAEB","background":"#050A14"}})"},
    {L"preset.planet.earth.blue-marble",L"builtin.planet",L"Earth – Blue Marble",L"Ein Blick über den Atlantik zwischen Südamerika und Afrika.",
        LR"({"animation":{"earthSurface":true,"earthLongitude":-32,"rotation":0.023,"orbitSpeed":0.002,"cameraDistance":4.35,"framingX":0.455,"lightAzimuth":9,"lightElevation":13,"surfaceDetail":1,"atmosphere":0.15},"palette":{"foreground":"#D3DFEB","background":"#060B15"}})"},
    {L"preset.planet.earth.night-edge",L"builtin.planet",L"Earth – Night Edge",L"Der blaue Atmosphärensaum am Übergang in den Erdschatten.",
        LR"({"animation":{"earthSurface":true,"earthLongitude":12,"rotation":0.020,"orbitSpeed":0.001,"cameraDistance":4.35,"framingX":0.455,"lightAzimuth":-79,"lightElevation":11,"ambient":0.05,"surfaceDetail":0.9,"atmosphere":0.22},"palette":{"foreground":"#A6BED9","background":"#03060E"}})"},
};
}
std::vector<Item> library(const std::filesystem::path& root) {
    std::vector<Item> items;
    for (const auto& desc : generators())
        items.push_back({std::wstring(desc.wallpaper),std::wstring(desc.title),L"Prozedural",std::wstring(desc.description)});
    items.push_back({L"builtin.segel",L"Segel",L"ASCII-Clip",L"Mitgelieferter Beispielclip."});
    if (!control::isPlainFile(executableDir()/L"segel.json")) items.back().available = false;
    scan(root/L"items",[&](const std::filesystem::path& path) {
        const auto id = path.filename().wstring();
        if (!control::isUuid(id)) return;
        Item item{id,id,L"ASCII-Clip"};
        try {
            control::itemConfig(id,root);
            const auto manifest = readJson(path/L"manifest.json",control::maxFrame);
            item.name = manifest.GetNamedString(L"name");
            const auto meta = manifest.GetNamedObject(L"metadata",json::JsonObject{});
            item.description = meta.GetNamedString(L"description",L"Importierter ASCII-Clip.");
            const auto author = meta.GetNamedString(L"author",L"");
            if (!author.empty()) item.description += L" · "+std::wstring(author);
        } catch (...) {
            item.available = false;
            item.description = L"Datei fehlt oder das Manifest ist ungültig.";
        }
        items.push_back(std::move(item));
    });
    std::vector<Item> presets;
    for (const auto& preset : starterPresets)
        presets.push_back({std::wstring(preset.source),std::wstring(preset.title),L"Preset",
            std::wstring(preset.description),std::wstring(preset.id),std::wstring(preset.overrides)});
    scan(root/L"presets",[&](const std::filesystem::path& path) {
        if (path.extension()!=L".json" || !control::isPlainFile(path)) return;
        const auto id = path.stem().wstring();
        if (!control::isUuid(id)) return;
        Item item{L"",id,L"Preset",L"",id};
        try {
            const auto preset = readJson(path,control::maxFrame);
            const auto version = exactInt(preset.GetNamedNumber(L"presetVersion"),1,2);
            if (preset.GetNamedString(L"id")!=id)
                throw std::invalid_argument("invalid preset");
            item.id = preset.GetNamedString(L"wallpaperId");
            item.name = preset.GetNamedString(L"name");
            const auto changes = preset.GetNamedObject(L"overrides");
            item.changes = changes.Stringify();
            const auto base = std::ranges::find(items,item.id,&Item::id);
            if (base==items.end() || !base->available) throw std::invalid_argument("preset asset missing");
            if (const auto* desc = generator(item.id)) {
                if (version==2 && preset.GetNamedNumber(L"generatorVersion")!=desc->version)
                    throw std::invalid_argument("unknown preset generator version");
                readParameters(*desc,changes.GetNamedObject(L"animation",json::JsonObject{}),version==1);
            }
            const auto config = control::itemConfig(item.id,root);
            control::mergeSettings(config,changes);
            item.description = L"Preset · "+base->name;
        } catch (...) {
            item.available = false;
            item.description = L"Wallpaper fehlt oder das Preset ist ungültig.";
        }
        presets.push_back(std::move(item));
    });
    items.insert(items.end(),std::make_move_iterator(presets.begin()),std::make_move_iterator(presets.end()));
    const auto favorites = favoriteSettings(preferences(root));
    for (auto& item : items) {
        try { item.favorite = favorites.GetNamedBoolean(item.preset.empty() ? item.id : item.preset,false); }
        catch (...) {}
    }
    std::stable_sort(items.begin(),items.end(),[](const Item& a,const Item& b) {
        return CompareStringOrdinal(a.name.c_str(),-1,b.name.c_str(),-1,TRUE)==CSTR_LESS_THAN;
    });
    return items;
}
std::filesystem::path chooseClip(HWND window) {
    winrt::com_ptr<IFileOpenDialog> dialog;
    hrCheck(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(dialog.put())),"file dialog");
    constexpr COMDLG_FILTERSPEC filter{L"ASCII-Clips (*.json)",L"*.json"};
    hrCheck(dialog->SetFileTypes(1,&filter),"file filter");
    hrCheck(dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST),"file options");
    const auto shown = dialog->Show(window);
    if (shown==HRESULT_FROM_WIN32(ERROR_CANCELLED)) return {};
    hrCheck(shown,"choose ASCII clip");
    winrt::com_ptr<IShellItem> item;
    hrCheck(dialog->GetResult(item.put()),"chosen ASCII clip");
    wchar_t* file{};
    hrCheck(item->GetDisplayName(SIGDN_FILESYSPATH,&file),"ASCII clip path");
    const std::unique_ptr<void,decltype(&CoTaskMemFree)> memory(file,CoTaskMemFree);
    return file;
}
std::wstring importClip(const std::filesystem::path& file,const std::filesystem::path& root) {
    const auto id = control::uuid();
    const auto items = root/L"items";
    std::filesystem::create_directories(items);
    if (!control::isPlainFile(root,true) || !control::isPlainFile(items,true))
        throw std::runtime_error("library directory is redirected");
    const auto staging = items/(L".import-"+id);
    if (!std::filesystem::create_directory(staging)) throw std::runtime_error("could not stage the import");
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::error_code error; std::filesystem::remove_all(path,error); }
    } cleanup{staging};
    const auto copy = staging/L"clip.json";
    {
        std::ifstream in(file,std::ios::binary);
        std::ofstream out(copy,std::ios::binary);
        std::array<char,32768> buffer;
        size_t total{};
        while (in.read(buffer.data(),buffer.size()) || in.gcount()) {
            total += size_t(in.gcount());
            if (total>clipLimit) throw std::invalid_argument("clip exceeds 8 MiB");
            out.write(buffer.data(),in.gcount());
        }
        out.close();
        if (!in.eof() || in.bad() || !out) throw std::runtime_error("clip could not be copied");
    }
    loadClip(copy,clipLimit,residentLimit);
    const auto clip = readJson(copy,clipLimit);
    json::JsonObject manifest, source, preview, meta;
    manifest.SetNamedValue(L"id",string(id));
    manifest.SetNamedValue(L"manifestVersion",number(1));
    manifest.SetNamedValue(L"assetRevision",number(1));
    manifest.SetNamedValue(L"kind",string(L"clip"));
    auto name = file.stem().wstring();
    if (name.size()>128) name.resize(128);
    manifest.SetNamedValue(L"name",string(name));
    source.SetNamedValue(L"type",string(L"clip"));
    source.SetNamedValue(L"file",string(L"clip.json"));
    source.SetNamedValue(L"schemaVersion",number(1));
    preview.SetNamedValue(L"sampleTimeMs",number(0));
    const auto originalMeta = clip.GetNamedObject(L"metadata",json::JsonObject{});
    for (auto key : {L"author",L"description"})
        if (originalMeta.HasKey(key)) meta.SetNamedValue(key,string(std::wstring_view(originalMeta.GetNamedString(key)).substr(0,256)));
    meta.SetNamedValue(L"width",clip.GetNamedValue(L"width"));
    meta.SetNamedValue(L"height",clip.GetNamedValue(L"height"));
    manifest.SetNamedValue(L"metadata",meta);
    manifest.SetNamedValue(L"preview",preview);
    manifest.SetNamedValue(L"source",source);
    manifest.SetNamedValue(L"parameters",json::JsonObject{});
    control::writeJson(staging/L"manifest.json",manifest,false);
    winCheck(MoveFileExW(staging.c_str(),(items/id).c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE,"publish clip");
    return id;
}
std::wstring savePreset(const Item& item,std::wstring_view name,const json::JsonObject& changes,const std::filesystem::path& root) {
    if (name.empty() || name.size()>128) throw std::invalid_argument("Preset name must contain 1–128 characters");
    const auto id = control::uuid();
    json::JsonObject preset;
    const auto* desc = generator(item.id);
    if (desc) {
        readParameters(*desc,changes.GetNamedObject(L"animation",json::JsonObject{}));
        preset.SetNamedValue(L"generatorVersion",number(desc->version));
    }
    preset.SetNamedValue(L"presetVersion",number(desc ? 2 : 1));
    preset.SetNamedValue(L"id",string(id));
    preset.SetNamedValue(L"name",string(name));
    preset.SetNamedValue(L"wallpaperId",string(item.id));
    preset.SetNamedValue(L"overrides",changes);
    control::writeJson(root/L"presets"/(id+L".json"),preset,false);
    return id;
}
void setFavorite(std::wstring_view id,bool favorite,const std::filesystem::path& root) {
    std::filesystem::create_directories(root);
    const auto file = root/L"library-settings.lock";
    const auto raw = CreateFileW(file.c_str(),GENERIC_READ | GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    winCheck(raw!=INVALID_HANDLE_VALUE,"lock library settings");
    Handle lock(raw);
    auto prefs = preferences(root);
    auto favorites = favoriteSettings(prefs);
    favorites.SetNamedValue(id,json::JsonValue::CreateBooleanValue(favorite));
    prefs.SetNamedValue(L"favorites",favorites);
    control::writeJson(root/L"library-settings.json",prefs);
}
}
