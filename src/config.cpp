#include "config.hpp"
#include "json_file.hpp"
#include "platform.hpp"
#include <algorithm>
#include <climits>
#include <cmath>

namespace paper {
static int integer(std::wstring_view s) {
    if (s.empty() || s.find_first_not_of(L"0123456789") != s.npos) throw std::invalid_argument("expected a number");
    return std::stoi(std::wstring(s));
}
Settings settings(int argc, wchar_t** argv) {
    Settings result;
#ifdef PAPER_PORTABLE
    bool desktopRequested = false;
#endif
    result.log = executableDir() / "paperengine.log";
    result.file = executableDir() / "paperengine.json";
    for (int i = 1; i < argc; ++i) {
        std::wstring_view arg(argv[i]);
        auto next = [&]() -> std::wstring_view {
            if (++i == argc) throw std::invalid_argument("missing argument for " + utf8(arg));
            return argv[i];
        };
        if (arg == L"--preview") result.preview = true;
#ifdef PAPER_PORTABLE
        else if (arg == L"--desktop") desktopRequested = true;
#endif
        else if (arg == L"--sample-1080") result.sample1080 = result.preview = true;
        else if (arg == L"--config") { result.file = std::filesystem::absolute(next()); result.explicitConfig = true; }
        else if (arg == L"--log") result.log = next();
        else if (arg == L"--fps") result.overrideFps = integer(next());
        else if (arg == L"--seconds") result.seconds = integer(next());
        else if (arg == L"--interaction-key") {
            const auto key=next();
            if (key==L"off") result.interactionKey=0;
            else if (key==L"Space") result.interactionKey=VK_SPACE;
            else if (key.size()==1 && key.front()>=L'A' && key.front()<=L'Z') result.interactionKey=key.front();
            else if (key.size()>=2 && key.front()==L'F') {
                const int number=integer(key.substr(1));
                if (number<1 || number>12) throw std::invalid_argument("interaction key must be F1 through F12");
                result.interactionKey=VK_F1+number-1;
            } else throw std::invalid_argument("interaction key must be Space, A-Z, F1-F12 or off");
        }
        else if (arg == L"--renderer") {
            auto name = next();
            if (name != L"directwrite" && name != L"directxtk") throw std::invalid_argument("unknown renderer");
            result.sprites = name == L"directxtk";
        }
        else if (arg == L"--pause") result.command = Command::pause;
        else if (arg == L"--resume") result.command = Command::resume;
        else if (arg == L"--stop") result.command = Command::stop;
        else if (arg == L"--stats") result.command = Command::stats;
        else if (arg == L"--profile-animation") result.profile = true;
        else if (arg == L"--apply-config") result.command = Command::applyConfig;
        else if (arg == L"--reload") result.command = Command::reload;
        else throw std::invalid_argument("unknown argument: " + utf8(arg));
    }
#ifdef PAPER_PORTABLE
    if (!desktopRequested) result.preview = true;
#endif
    if (result.overrideFps && (*result.overrideFps<1 || *result.overrideFps>maxFps))
        throw std::invalid_argument("fps must be between 1 and " + std::to_string(maxFps));
    if (result.seconds > INT_MAX / 1000) throw std::invalid_argument("duration too long");
    return result;
}

static const auto defaultInputBudget = size_t{8}*1024*1024;
static const auto defaultResidentBudget = size_t{32}*1024*1024;
static size_t budget(const json::JsonObject& object, std::wstring_view key, size_t fallback) {
    if (!object.HasKey(key)) return fallback;
    return size_t(exactInt(object.GetNamedNumber(key),1,PlaybackTime::maxSpeed));
}
static std::array<int,2> pair(const json::JsonObject& object, std::wstring_view key, int minimum) {
    const auto values = object.GetNamedArray(key);
    if (values.Size()!=2) throw std::invalid_argument("expected two cell coordinates or dimensions");
    return {int(exactInt(values.GetNumberAt(0),minimum,INT_MAX)),
            int(exactInt(values.GetNumberAt(1),minimum,INT_MAX))};
}
static uint32_t color(const winrt::hstring& value) {
    if (value.size()!=7 || value[0]!=L'#') throw std::invalid_argument("expected #RRGGBB");
    uint32_t result = 0;
    for (uint32_t i=1;i<7;++i) {
        const auto ch = value[i];
        if (ch>=L'0' && ch<=L'9') result = result*16+ch-L'0';
        else if (ch>=L'A' && ch<=L'F') result = result*16+ch-L'A'+10;
        else if (ch>=L'a' && ch<=L'f') result = result*16+ch-L'a'+10;
        else throw std::invalid_argument("expected #RRGGBB");
    }
    return result;
}
static void fields(const json::JsonObject& obj, std::initializer_list<std::wstring_view> names) {
    for (const auto& entry : obj) {
        const auto name = entry.Key();
        if (std::find(names.begin(),names.end(),std::wstring_view(name))==names.end())
            throw std::invalid_argument("unexpected setting: "+utf8(name));
    }
}
static double parameter(const json::JsonObject& obj, std::wstring_view key, double fallback, double min, double max) {
    const auto value = obj.HasKey(key) ? obj.GetNamedNumber(key) : fallback;
    if (!std::isfinite(value) || value < min || value > max)
        throw std::invalid_argument("calibration out of range: " + utf8(key));
    return value;
}
static MonitorCalibration readCalibration(const json::JsonObject& monitors) {
    MonitorCalibration result;
    for (const auto& entry : monitors) {
        if (entry.Key().empty()) throw std::invalid_argument("empty calibration target");
        const auto value = monitors.GetNamedObject(entry.Key());
        fields(value,{L"scale",L"scaleY",L"offsetX",L"offsetY",L"referenceRaster"});
        Calibration calibration{
            parameter(value,L"scale",1,0.25,4),
            parameter(value,L"offsetX",0,-1000000,1000000),
            parameter(value,L"offsetY",0,-1000000,1000000)};
        if (value.HasKey(L"scaleY")) calibration.scaleY = parameter(value,L"scaleY",1,0.25,4);
        if (value.HasKey(L"referenceRaster")) calibration.referenceRaster = value.GetNamedBoolean(L"referenceRaster");
        result.emplace(std::wstring(entry.Key()),calibration);
    }
    return result;
}
GeneratorParams readParameters(const GeneratorDesc& desc,const json::JsonObject& animation,bool legacy) {
    auto values = desc.defaults;
    for (const auto& entry : animation) {
        const auto name = entry.Key();
        const auto key = std::wstring_view(name);
        if (key==L"type" || (key==L"file" && desc.type==SourceType::clip)) continue;
        if (key==L"generatorVersion" && !legacy && desc.type!=SourceType::clip) {
            if (entry.Value().GetNumber()!=desc.version) throw std::invalid_argument("unsupported generatorVersion");
            continue;
        }
        const auto field = std::ranges::find(desc.fields,key,&ParamField::id);
        if (field==desc.fields.end() || (legacy && !field->legacy))
            throw std::invalid_argument("unexpected animation parameter: "+utf8(key));
        std::visit([&](auto member) {
            using Value = std::remove_cvref_t<decltype(values.*member)>;
            const auto raw = entry.Value();
            if constexpr (std::is_same_v<Value,double>) values.*member = raw.GetNumber();
            else if constexpr (std::is_same_v<Value,int>)
                values.*member = int(exactInt(raw.GetNumber(),int64_t(field->minimum),int64_t(field->maximum)));
            else if constexpr (std::is_same_v<Value,bool>) values.*member = raw.GetBoolean();
            else if constexpr (std::is_same_v<Value,std::wstring>) values.*member = raw.GetString();
            else values.*member = pair(animation,key,int(field->minimum));
        },field->member);
    }
    validateParameters(desc,values);
    return values;
}
json::JsonObject writeParameters(const GeneratorDesc& desc,const GeneratorParams& params) {
    json::JsonObject result;
    for (const auto& field : desc.fields) {
        const auto value = std::visit([&](auto member) -> json::IJsonValue {
            const auto& v = params.*member;
            using Value = std::remove_cvref_t<decltype(v)>;
            if constexpr (std::is_same_v<Value,std::wstring>) return json::JsonValue::CreateStringValue(v);
            else if constexpr (std::is_same_v<Value,bool>) return json::JsonValue::CreateBooleanValue(v);
            else if constexpr (std::is_same_v<Value,std::array<int,2>>) {
                json::JsonArray components;
                for (int coordinate : v) components.Append(json::JsonValue::CreateNumberValue(coordinate));
                return components;
            } else return json::JsonValue::CreateNumberValue(v);
        },field.member);
        result.SetNamedValue(field.id,value);
    }
    return result;
}
Selection loadSelection(const Settings& settings, const ValidatedSpec* active,
                        PreparedAsset activeClip, size_t activeBytes) try {
    Selection selection;
    auto& spec = selection.spec;
    spec.params = generator(SourceType::wave)->defaults;
    size_t inputBudget = defaultInputBudget, residentBudget = defaultResidentBudget;
    json::JsonObject obj;
    int version = 1;
    if (!settings.configJson.empty() || settings.explicitConfig || std::filesystem::exists(settings.file)) {
        obj = settings.configJson.empty() ? readJson(settings.file,defaultInputBudget)
                                          : json::JsonObject::Parse(settings.configJson);
        if (!obj.HasKey(L"schemaVersion")) {
            selection.fps = int(exactInt(obj.GetNamedNumber(L"fps"),1,maxFps));
        } else {
            version = int(exactInt(obj.GetNamedNumber(L"schemaVersion"),1,2));
            fields(obj,{L"schemaVersion",L"fps",L"animation",L"playback",L"palette",L"budgets",L"calibration"});
            if (obj.HasKey(L"calibration")) selection.calibration = readCalibration(obj.GetNamedObject(L"calibration"));
            if (obj.HasKey(L"fps")) selection.fps = int(exactInt(obj.GetNamedNumber(L"fps"),1,maxFps));
            if (obj.HasKey(L"playback")) {
                const auto playback = obj.GetNamedObject(L"playback");
                fields(playback,{L"loop",L"speedPermille"});
                if (playback.HasKey(L"loop")) spec.loop = playback.GetNamedBoolean(L"loop");
                if (playback.HasKey(L"speedPermille"))
                    selection.speed = exactInt(playback.GetNamedNumber(L"speedPermille"),1,PlaybackTime::maxSpeed);
            }
            if (obj.HasKey(L"palette")) {
                const auto colors = obj.GetNamedObject(L"palette");
                fields(colors,{L"foreground",L"background"});
                if (colors.HasKey(L"foreground")) selection.theme.foreground = color(colors.GetNamedString(L"foreground"));
                if (colors.HasKey(L"background")) selection.theme.background = color(colors.GetNamedString(L"background"));
            }
            if (obj.HasKey(L"budgets")) {
                const auto budgets = obj.GetNamedObject(L"budgets");
                fields(budgets,{L"inputBytes",L"residentBytes"});
                inputBudget = budget(budgets,L"inputBytes",inputBudget);
                residentBudget = budget(budgets,L"residentBytes",residentBudget);
            }
            if (obj.HasKey(L"animation")) {
                const auto animation = obj.GetNamedObject(L"animation");
                const auto type = animation.GetNamedString(L"type");
                if (const auto* desc = generator(std::wstring_view(type)); desc && desc->id==std::wstring_view(type)) {
                    if (version==1 && desc->type!=SourceType::wave && desc->type!=SourceType::torus)
                        throw std::invalid_argument("generator requires config schemaVersion 2");
                    if (version==2 && !animation.HasKey(L"generatorVersion"))
                        throw std::invalid_argument("missing animation.generatorVersion");
                    spec.type = desc->type;
                    spec.params = readParameters(*desc,animation,version==1);
                    spec.origin = spec.params.origin;
                    spec.size = spec.params.size;
                    if (spec.type==SourceType::wave)
                        std::ranges::transform(spec.params.ramp,spec.ramp.begin(),[](wchar_t ch) { return glyphId(char(ch)); });
                } else if (type==L"geometry" || type==L"diagnostic_map") {
                    fields(animation,{L"type"});
                    spec.type = type==L"geometry" ? SourceType::geometry : SourceType::diagnosticMap;
                } else if (type==L"clip") {
                    fields(animation,{L"type",L"file",L"originCell"});
                    const auto path = animation.GetNamedString(L"file");
                    if (path.empty()) throw std::invalid_argument("clip file is empty");
                    spec.type = SourceType::clip;
                    spec.file = (settings.file.parent_path()/std::filesystem::path(path.c_str())).lexically_normal();
                    animation.SetNamedValue(L"file",json::JsonValue::CreateStringValue(spec.file.wstring()));
                } else {
                    throw std::invalid_argument("unknown animation type");
                }
                if (spec.type==SourceType::clip && animation.HasKey(L"originCell"))
                    spec.origin = pair(animation,L"originCell",INT_MIN);
            }
        }
    }
    obj.SetNamedValue(L"schemaVersion",json::JsonValue::CreateNumberValue(version));
    selection.configJson = obj.Stringify();
    if (settings.overrideFps) selection.fps = *settings.overrideFps;
    if (activeBytes>residentBudget) throw std::invalid_argument("active animation exceeds resident budget");
    if (spec.type==SourceType::clip) {
        auto asset = loadClip(spec.file,inputBudget,residentBudget-activeBytes);
        selection.residentBytes = asset->memoryBytes();
        selection.sameSource = active && spec==*active && activeClip && *asset==*activeClip;
        if (selection.sameSource) asset = std::move(activeClip);
        if (!selection.sameSource) selection.source = makeSource(spec,std::move(asset));
    } else {
        spec.loop = true;
        selection.sameSource = active && spec==*active;
        selection.updateInPlace = active && !selection.sameSource && canUpdateSource(*active,spec);
        selection.preserveMediaTime = active && active->type==spec.type && usesWorldLayout(spec.type) &&
                                      active->params.seed==spec.params.seed;
        if (spec.type==SourceType::torus) {
            const auto area = cellCount(spec.size[0],spec.size[1]);
            constexpr auto bytesPerCell = sizeof(float)+sizeof(GlyphId);
            if (!selection.sameSource && !selection.updateInPlace && area>(residentBudget-activeBytes)/bytesPerCell)
                throw std::invalid_argument("torus exceeds resident budget");
            selection.residentBytes = area*bytesPerCell;
        }
        if (usesWorldLayout(spec.type)) {
            selection.residentBytes = proceduralBytes(spec.type,spec.params);
            if ((selection.updateInPlace && selection.residentBytes>residentBudget) ||
                (!selection.sameSource && !selection.updateInPlace && selection.residentBytes>residentBudget-activeBytes))
                throw std::invalid_argument("generator exceeds resident budget");
        }
        if (!selection.sameSource && !selection.updateInPlace) selection.source = makeSource(spec,{});
    }
    return selection;
} catch (const winrt::hresult_error& e) {
    throw std::runtime_error("invalid animation/config JSON: "+winrt::to_string(e.message()));
}
}
