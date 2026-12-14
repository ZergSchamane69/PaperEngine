#include "manager/library.hpp"
#include "runtime/config.hpp"
#include <algorithm>
#include <iostream>
#include <limits>

using namespace paper;
using namespace paper::control;
using namespace paper::manager;
namespace {
void check(bool condition,const char* reason) {
    if (!condition) throw std::runtime_error(reason);
}
void rejected(const auto& operation,const char* reason) {
    try { operation(); }
    catch (...) { return; }
    throw std::runtime_error(reason);
}
}
int main() try {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    struct Apartment { ~Apartment() { winrt::uninit_apartment(); } } apartment;
    const auto root = std::filesystem::current_path()/(L"manager-test-"+uuid());
    struct Folder {
        std::filesystem::path root;
        ~Folder() { std::error_code error; std::filesystem::remove_all(root,error); }
    } cleanup{root};
    std::filesystem::create_directory(root);
    const auto libraryDir = root/L"Library";
    const auto original = root/L"Segel.json";
    std::filesystem::copy_file(executableDir()/L"segel.json",original);
    const auto first = importClip(original,libraryDir);
    const auto second = importClip(original,libraryDir);
    check(isUuid(first) && isUuid(second) && first!=second,"imports need distinct stable IDs");
    std::filesystem::remove(original);
    Settings settings;
    for (const int rate : {1,24,144,237,maxFps}) {
        settings.configJson = L"{\"fps\":" + std::to_wstring(rate) + L"}";
        check(loadSelection(settings).fps==rate,"custom FPS rejected by short config");
        settings.configJson = L"{\"schemaVersion\":2,\"fps\":" + std::to_wstring(rate) + L"}";
        check(loadSelection(settings).fps==rate,"custom FPS rejected by versioned config");
    }
    for (const auto invalid : {LR"({"fps":0})",LR"({"schemaVersion":1,"fps":1001})",LR"({"fps":144.5})"}) {
        settings.configJson = invalid;
        rejected([&] { loadSelection(settings); },"invalid FPS accepted");
    }
    settings.configJson = LR"({"fps":360})";
    settings.overrideFps = 144;
    check(loadSelection(settings).fps==144,"command-line FPS did not override the config");
    settings.overrideFps.reset();
    settings.configJson = itemConfig(first,libraryDir).Stringify();
    auto imported = loadSelection(settings);
    check(imported.spec.type==SourceType::clip && imported.residentBytes!=0,"imported copy must be playable");
    auto items = library(libraryDir);
    std::ofstream(original) << "{";
    rejected([&] { importClip(original,libraryDir); },"invalid input published");
    check(library(libraryDir).size()==items.size(),"a failed import added a library item");
    auto item = std::ranges::find(items,first,&Item::id);
    check(item!=items.end(),"import is missing from catalog");
    auto settingsPatch = json::JsonObject::Parse(LR"({"playback":{"speedPermille":1250}})");
    const auto preset = savePreset(*item,L"Segel schnell",settingsPatch,libraryDir);
    const auto preferencesFile = libraryDir/L"library-settings.json";
    writeJson(preferencesFile,json::JsonObject::Parse(LR"({"favorites":42,"other":17})"));
    check(library(libraryDir).size()==items.size()+1,"invalid favorites hid the catalog or new preset");
    check(readJson(preferencesFile,maxFrame).GetNamedNumber(L"favorites")==42,
          "listing the catalog rewrote preferences");
    setFavorite(first,true,libraryDir);
    check(readJson(preferencesFile,maxFrame).GetNamedNumber(L"other")==17,
          "repairing favorites discarded unrelated preferences");
    items = library(libraryDir);
    item = std::ranges::find(items,first,&Item::id);
    auto savedPreset = std::ranges::find(items,preset,&Item::preset);
    check(item!=items.end() && item->favorite && savedPreset!=items.end() &&
        savedPreset->id==item->id && savedPreset->available,"catalog state did not survive reload");
    std::filesystem::remove(libraryDir/L"items"/first/L"clip.json");
    items = library(libraryDir);
    check(!std::ranges::find(items,first,&Item::id)->available &&
        !std::ranges::find(items,preset,&Item::preset)->available,"missing asset not reflected in catalog");

    auto config = itemConfig(L"builtin.wave");
    const auto legacyPreset = uuid();
    auto legacy = json::JsonObject::Parse(LR"({"presetVersion":1,"wallpaperId":"builtin.torus","name":"Alter Torus",
        "overrides":{"animation":{"originCell":[-12,3],"sizeCells":[80,45]},"playback":{"speedPermille":900}}})");
    legacy.SetNamedValue(L"id",json::JsonValue::CreateStringValue(legacyPreset));
    writeJson(libraryDir/L"presets"/(legacyPreset+L".json"),legacy,false);
    items = library(libraryDir);
    const auto old = std::ranges::find(items,legacyPreset,&Item::preset);
    check(old!=items.end() && old->available,"v1 generator preset should remain selectable");
    const auto oldConfig = itemConfig(old->id,libraryDir);
    mergeSettings(oldConfig,json::JsonObject::Parse(old->changes));
    settings.configJson = oldConfig.Stringify();
    const auto oldSelection = loadSelection(settings);
    check(oldSelection.spec.origin==std::array{-12,3} && oldSelection.spec.size==std::array{80,45} &&
          oldSelection.speed==900,"v1 generator preset changed its parameters");
    check(readJson(libraryDir/L"presets"/(legacyPreset+L".json"),maxFrame).GetNamedNumber(L"presetVersion")==1,
          "reading a v1 preset should not rewrite it");
    auto shortConfig = json::JsonObject::Parse(LR"({"schemaVersion":1,"fps":30})");
    mergeSettings(shortConfig,json::JsonObject::Parse(LR"({"animation":{"amplitudeScale":1.5}})"));
    versionAnimation(shortConfig);
    settings.configJson = shortConfig.Stringify();
    check(loadSelection(settings).spec.params.amplitude==1.5,"legacy default wave could not take parameter patch");
    const auto& wave = *generator(SourceType::wave);
    const auto roundTrip = readParameters(wave,writeParameters(wave,wave.defaults));
    check(roundTrip==wave.defaults,"typed parameters did not round-trip");
    for (const auto invalid : {L"{\"amplitudeScale\":-1}",L"{\"spacingRows\":0}",L"{\"unknown\":4}",L"{\"ramp\":\"#\"}"})
        rejected([&] { readParameters(wave,json::JsonObject::Parse(invalid)); },"invalid generator parameter accepted");
    auto bad = wave.defaults;
    bad.amplitude = std::numeric_limits<double>::infinity();
    rejected([&] { validateParameters(wave,bad); },"infinite parameter accepted");
    bad.amplitude = std::numeric_limits<double>::quiet_NaN();
    rejected([&] { validateParameters(wave,bad); },"NaN parameter accepted");
    for (const auto& entry : items) {
        if (!entry.preset.starts_with(L"preset.")) continue;
        const auto document = itemConfig(entry.id,libraryDir);
        mergeSettings(document,json::JsonObject::Parse(entry.changes));
        versionAnimation(document);
        settings.configJson = document.Stringify();
        check(usesWorldLayout(loadSelection(settings).spec.type),"built-in preset did not produce its generator");
    }
    settings.configJson = LR"({"schemaVersion":2,"animation":{"type":"particle_flow","generatorVersion":1},"budgets":{"residentBytes":1000}})";
    rejected([&] { loadSelection(settings); },"undersized flow allocation budget accepted");
    const auto explorerItem=std::ranges::find(items,std::wstring(L"builtin.solar_explorer"),&Item::id);
    check(explorerItem!=items.end(),"Cosmic Explorer missing from library");
    const auto nightPreset=std::ranges::find(items,L"preset.solar.earth.city-lights",&Item::preset);
    check(nightPreset!=items.end() && nightPreset->id==L"builtin.solar_explorer","city lights catalog entry");
    auto nightConfig=itemConfig(nightPreset->id,libraryDir);
    mergeSettings(nightConfig,json::JsonObject::Parse(nightPreset->changes));
    settings.configJson=nightConfig.Stringify();
    const auto lights=loadSelection(settings).spec.params;
    check(lights.nightLights && lights.epochDay==.29 && lights.nightLightIntensity>1 && lights.cloudOcclusion>0,
          "city lights preset lost lighting or date");
    const auto& explorer=*generator(SourceType::solarExplorer);
    check(readParameters(explorer,writeParameters(explorer,lights))==lights,"night settings round trip");
    rejected([&] { readParameters(explorer,json::JsonObject::Parse(LR"({"twilightDegrees":0})")); },"zero twilight");
    const auto trip=json::JsonObject::Parse(LR"({"animation":{"focusBody":7,"logDistance":5.61,
        "yaw":-32,"pitch":46,"daysPerSecond":0.025,"epochDay":422,"orbitLines":false,"bodyLabels":true}})");
    const auto tripId=savePreset(*explorerItem,L"Saturnreise",trip,libraryDir);
    items=library(libraryDir);
    const auto journey=std::ranges::find(items,tripId,&Item::preset);
    check(journey!=items.end() && journey->available,"solar preset missing after reload");
    auto travelConfig=itemConfig(journey->id,libraryDir);
    mergeSettings(travelConfig,json::JsonObject::Parse(journey->changes));
    settings.configJson=travelConfig.Stringify();
    const auto restoredTrip=loadSelection(settings).spec.params;
    check(restoredTrip.focusBody==7 && restoredTrip.logDistance==5.61 && restoredTrip.yaw==-32 &&
        restoredTrip.pitch==46 && restoredTrip.daysPerSecond==.025 && restoredTrip.epochDay==422 &&
        !restoredTrip.orbitLines && restoredTrip.bodyLabels && restoredTrip.nightLights &&
        restoredTrip.nightLightIntensity==1,"solar preset lost navigation or simulation state");
    const auto& planet = *generator(SourceType::planet);
    check(readParameters(planet,writeParameters(planet,planet.defaults))==planet.defaults,"planet descriptor round trip");
    for (const auto invalid : {L"{\"cameraDistance\":0}",L"{\"cameraFov\":180}",L"{\"starCount\":2049}"})
        rejected([&] { readParameters(planet,json::JsonObject::Parse(invalid)); },"invalid planet parameter accepted");
    for (const auto id : {L"preset.planet.bluehour",L"preset.planet.crescent"})
        check(std::ranges::find(items,id,&Item::preset)!=items.end(),"planet preset missing");
    for (const auto id : {L"preset.planet.earth.daylight",L"preset.planet.earth.blue-marble",
                          L"preset.planet.earth.night-edge"}) {
        const auto entry = std::ranges::find(items,id,&Item::preset);
        check(entry!=items.end(),"Earth preset missing");
        auto earth = itemConfig(entry->id,libraryDir);
        mergeSettings(earth,json::JsonObject::Parse(entry->changes));
        settings.configJson = earth.Stringify();
        check(loadSelection(settings).spec.params.earthSurface,"Earth preset lost its natural palette");
    }
    const auto planetItem = std::ranges::find(items,std::wstring(L"builtin.planet"),&Item::id);
    check(planetItem!=items.end(),"planet library item missing");
    const auto planetEdits = json::JsonObject::Parse(LR"({"animation":{"cameraDistance":4.25,"lightAzimuth":98,"starCount":0}})");
    const auto savedPlanetId = savePreset(*planetItem,L"Planet Referenz",planetEdits,libraryDir);
    items = library(libraryDir);
    const auto loadedPlanet = std::ranges::find(items,savedPlanetId,&Item::preset);
    check(loadedPlanet!=items.end() && loadedPlanet->available,"saved planet preset not available");
    auto loadedGlobe = itemConfig(loadedPlanet->id,libraryDir);
    mergeSettings(loadedGlobe,json::JsonObject::Parse(loadedPlanet->changes));
    settings.configJson = loadedGlobe.Stringify();
    const auto loadedParams = loadSelection(settings).spec.params;
    check(loadedParams.cameraDistance==4.25 && loadedParams.lightAzimuth==98 && loadedParams.count==0,
          "saved planet preset lost parameters");
    auto globe = itemConfig(L"builtin.planet");
    settings.configJson = globe.Stringify();
    auto activePlanet = loadSelection(settings);
    auto globeEdit = json::JsonObject::Parse(LR"({"animation":{"cameraFov":53}})");
    mergeSettings(globe,globeEdit);
    settings.configJson = globe.Stringify();
    check(loadSelection(settings,&activePlanet.spec,{},activePlanet.residentBytes).updateInPlace,"planet slider must edit in place");
    const auto bytes = std::to_wstring(2*activePlanet.residentBytes-1);
    mergeSettings(globe,json::JsonObject::Parse(LR"({"animation":{"seed":123}})"));
    globe.SetNamedValue(L"budgets",json::JsonObject::Parse(LR"({"residentBytes":)"+bytes+L"}"));
    settings.configJson = globe.Stringify();
    rejected([&] { loadSelection(settings,&activePlanet.spec,{},activePlanet.residentBytes); },"planet swap exceeded storage budget");
    SavedSelection a{uuid(),L"builtin.wave",L"Welle",L"custom",uuid(),L"",config};
    saveActive(root,a,L"");
    SavedSelection b{uuid(),L"builtin.torus",L"Torus",L"custom",uuid(),L"",itemConfig(L"builtin.torus")};
    rejected([&] { saveActive(root,b,L""); },"stale store revision accepted");
    check(readActive(root)->revision==a.revision,"failed commit changed the active file");
    saveActive(root,b,a.revision);
    check(readActive(root)->revision==b.revision && readActive(root)->request==b.request,"commit identity lost");
    check(readBackup(root)->revision==a.revision,"backup did not retain former active selection");
    {
        Handle occupied(CreateFileW((root/L"active.lock").c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr));
        check(occupied.value!=INVALID_HANDLE_VALUE,"could not lock fixture");
        rejected([&] { saveActive(root,a,b.revision); },"store ignored competing writer");
    }
    check(readActive(root)->revision==b.revision,"contending writer damaged active selection");
    std::ofstream(root/L"active.json",std::ios::trunc) << "{";
    check(readActive(root)->revision==a.revision,"invalid active file did not fall back to backup");
    saveActive(root,b,a.revision);
    check(readActive(root)->revision==b.revision && readBackup(root)->revision==a.revision,"repair damaged backup");
    std::cout << "Import, presets, favorites, missing files, store conflicts and backup recovery passed.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
} catch (const winrt::hresult_error& e) {
    std::cerr << winrt::to_string(e.message()) << '\n';
    return 1;
}
