#include "pipe.hpp"
#include <sddl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

namespace paper::control {
namespace {
struct Identity {
    std::wstring logon;
    LUID authentication{};
    DWORD integrity{}, session{};
};
std::vector<BYTE> tokenValue(HANDLE token,TOKEN_INFORMATION_CLASS kind) {
    DWORD size{};
    GetTokenInformation(token,kind,nullptr,0,&size);
    std::vector<BYTE> value(size);
    winCheck(GetTokenInformation(token,kind,value.data(),size,&size)!=FALSE,"pipe token information");
    return value;
}
Identity identity(HANDLE process) {
    HANDLE raw{};
    winCheck(OpenProcessToken(process,TOKEN_QUERY,&raw)!=FALSE,"pipe process token");
    Handle token(raw);
    auto groups = tokenValue(raw,TokenGroups);
    auto label = tokenValue(raw,TokenIntegrityLevel);
    auto stats = tokenValue(raw,TokenStatistics);
    auto session = tokenValue(raw,TokenSessionId);
    const auto& list = *reinterpret_cast<const TOKEN_GROUPS*>(groups.data());
    Identity result;
    for (DWORD i=0;i<list.GroupCount;++i) {
        if ((list.Groups[i].Attributes & SE_GROUP_LOGON_ID)!=SE_GROUP_LOGON_ID) continue;
        wchar_t* sid{};
        winCheck(ConvertSidToStringSidW(list.Groups[i].Sid,&sid)!=FALSE,"pipe logon SID");
        const std::unique_ptr<void,decltype(&LocalFree)> memory(sid,LocalFree);
        result.logon = sid;
        break;
    }
    if (result.logon.empty()) throw std::runtime_error("no interactive logon SID");
    auto sid = reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(label.data())->Label.Sid;
    result.integrity = *GetSidSubAuthority(sid,*GetSidSubAuthorityCount(sid)-1);
    result.authentication = reinterpret_cast<const TOKEN_STATISTICS*>(stats.data())->AuthenticationId;
    result.session = *reinterpret_cast<const DWORD*>(session.data());
    return result;
}
const Identity& local() {
    static const Identity id = identity(GetCurrentProcess());
    return id;
}
std::wstring pipeName(unsigned slot) {
    const auto& id = local();
    return L"\\\\.\\pipe\\PaperEngine.v1."+std::to_wstring(id.session)+L"."+id.logon+L"."+std::to_wstring(slot);
}
std::filesystem::path imagePath(HANDLE process) {
    std::wstring result(32768,L'\0');
    DWORD size = static_cast<DWORD>(result.size());
    winCheck(QueryFullProcessImageNameW(process,0,result.data(),&size)!=FALSE,"pipe process image");
    result.resize(size);
    return result;
}
bool sameFile(const std::filesystem::path& a,const std::filesystem::path& b) {
    std::error_code error;
    return std::filesystem::equivalent(a,b,error);
}
bool verifiedPeer(HANDLE pipe,bool server,bool& writer) try {
    ULONG pid{};
    winCheck((server ? GetNamedPipeClientProcessId(pipe,&pid) : GetNamedPipeServerProcessId(pipe,&pid))!=FALSE,"pipe peer");
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
    winCheck(process.value!=nullptr,"open pipe peer");
    const auto remote = identity(process.value);
    if (remote.session!=local().session || remote.logon!=local().logon ||
        remote.integrity!=local().integrity ||
        remote.authentication.HighPart!=local().authentication.HighPart ||
        remote.authentication.LowPart!=local().authentication.LowPart) return false;
    const auto image = imagePath(process.value);
    const auto exe = imagePath(GetCurrentProcess());
    writer = sameFile(image,exe) || sameFile(image,executableDir()/L"PaperEngine.Manager.exe");
    if (!server) return sameFile(image,exe) || sameFile(image,executableDir()/L"PaperEngine.exe");
    return true;
} catch (const std::exception&) { return false; }
std::vector<char> encode(const json::JsonObject& value) {
    const auto payload = utf8(value.Stringify());
    if (payload.size()>maxFrame) throw std::length_error("pipe frame too large");
    const auto length = static_cast<uint32_t>(payload.size());
    std::vector<char> bytes(sizeof(length)+length);
    std::memcpy(bytes.data(),&length,sizeof(length));
    std::memcpy(bytes.data()+sizeof(length),payload.data(),length);
    return bytes;
}
json::JsonObject decode(const char* bytes,DWORD size) {
    uint32_t length{};
    if (size < sizeof(length)) throw std::runtime_error("truncated pipe header");
    std::memcpy(&length,bytes,sizeof(length));
    if (length>maxFrame || length!=size-sizeof(length)) throw std::runtime_error("invalid pipe frame length");
    return json::JsonObject::Parse(winrt::to_hstring(std::string_view(bytes+sizeof(length),length)));
}
HANDLE connect() {
    // FILE_WRITE_DATA excludes the right to create another server instance.
    for (unsigned i=0;i<pipeSlots;++i) {
        const auto pipe = CreateFileW(pipeName(i).c_str(),
            FILE_READ_DATA | FILE_WRITE_DATA | FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES | SYNCHRONIZE,
            0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION,nullptr);
        if (pipe!=INVALID_HANDLE_VALUE) return pipe;
    }
    throw std::system_error(static_cast<int>(GetLastError()),std::system_category(),"connect to PaperEngine");
}
}
std::wstring uuid() {
    GUID guid{};
    hrCheck(CoCreateGuid(&guid),"request identity");
    wchar_t id[39]{};
    if (!StringFromGUID2(guid,id,39)) throw std::runtime_error("could not format identity");
    return std::wstring(id+1,36);
}
json::JsonObject message(std::wstring_view type,std::wstring_view request) {
    json::JsonObject object;
    object.SetNamedValue(L"v",json::JsonValue::CreateNumberValue(1));
    object.SetNamedValue(L"type",json::JsonValue::CreateStringValue(type));
    object.SetNamedValue(L"requestId",json::JsonValue::CreateStringValue(request));
    return object;
}
bool startSibling(const wchar_t* name,const wchar_t* arguments) {
    const auto path = executableDir()/name;
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",path.c_str(),arguments,path.parent_path().c_str(),SW_SHOWNORMAL))>32;
}
HANDLE readyEvent() {
    const auto name = L"Local\\PaperEngine.Ready.v1."+local().logon;
    return CreateEventW(nullptr,FALSE,FALSE,name.c_str());
}
Client::Client(HANDLE stop) : stop_(stop), pipe_(connect()), event_(CreateEventW(nullptr,TRUE,FALSE,nullptr)) {
    winCheck(event_.value!=nullptr,"pipe client event");
    bool writer{};
    if (!verifiedPeer(pipe_.value,false,writer)) throw std::runtime_error("PaperEngine pipe identity mismatch");
    DWORD mode = PIPE_READMODE_MESSAGE;
    winCheck(SetNamedPipeHandleState(pipe_.value,&mode,nullptr,nullptr)!=FALSE,"pipe message mode");
}
Client::~Client() = default;
DWORD Client::wait(OVERLAPPED& operation,BOOL success,DWORD size,DWORD timeout) {
    if (success) return size;
    winCheck(GetLastError()==ERROR_IO_PENDING,"pipe request");
    HANDLE events[]{event_.value,stop_};
    const auto result = WaitForMultipleObjects(stop_ ? 2 : 1,events,FALSE,timeout);
    if (result!=WAIT_OBJECT_0) {
        CancelIoEx(pipe_.value,&operation);
        GetOverlappedResult(pipe_.value,&operation,&size,TRUE);
        throw std::runtime_error(result==WAIT_TIMEOUT ? "IPC timeout" : "IPC cancelled");
    }
    winCheck(GetOverlappedResult(pipe_.value,&operation,&size,FALSE)!=FALSE,"pipe response");
    return size;
}
void Client::send(const json::JsonObject& object) {
    const auto bytes = encode(object);
    OVERLAPPED operation{};
    operation.hEvent = event_.value;
    ResetEvent(event_.value);
    DWORD count{};
    const BOOL done = WriteFile(pipe_.value,bytes.data(),DWORD(bytes.size()),&count,&operation);
    if (wait(operation,done,count,3000)!=bytes.size()) throw std::runtime_error("partial pipe write");
}
json::JsonObject Client::receive(bool watch) {
    std::vector<char> bytes(maxFrame+sizeof(uint32_t));
    OVERLAPPED operation{};
    operation.hEvent = event_.value;
    ResetEvent(event_.value);
    DWORD count{};
    const BOOL done = ReadFile(pipe_.value,bytes.data(),DWORD(bytes.size()),&count,&operation);
    return decode(bytes.data(),wait(operation,done,count,watch ? INFINITE : 5000));
}

struct Server::Slot {
    enum class Operation { connect, read, write };
    Handle pipe;
    Handle event{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
    OVERLAPPED io{};
    Operation operation{};
    bool pending{}, writer{}, deferred{};
    DWORD transferred{}, error{};
    uint64_t connection{};
    std::vector<char> input, output, queued;
    Time expires = Time::max();
    explicit Slot(HANDLE handle) : pipe(handle) {
        winCheck(event.value!=nullptr,"pipe server event");
        listen();
    }
    ~Slot() { cancel(); }
    void cancel() {
        if (!pending) return;
        CancelIoEx(pipe.value,&io);
        GetOverlappedResult(pipe.value,&io,&transferred,TRUE);
        pending = false;
    }
    void begin(Operation type) {
        operation = type;
        io = {};
        io.hEvent = event.value;
        ResetEvent(event.value);
        transferred = error = 0;
    }
    void finish(BOOL done) {
        error = done ? ERROR_SUCCESS : GetLastError();
        pending = error==ERROR_IO_PENDING;
        if (operation==Operation::connect && error==ERROR_PIPE_CONNECTED) error = ERROR_SUCCESS;
        if (!pending) SetEvent(event.value);
    }
    void listen() {
        cancel();
        DisconnectNamedPipe(pipe.value);
        ++connection;
        writer = deferred = false;
        expires = Time::max();
        std::vector<char>().swap(input);
        std::vector<char>().swap(output);
        queued.clear();
        begin(Operation::connect);
        finish(ConnectNamedPipe(pipe.value,&io));
    }
    void read(bool waiting = false) {
        deferred = waiting;
        expires = waiting ? Time::max() : Clock::now()+std::chrono::seconds(5);
        input.resize(maxFrame+sizeof(uint32_t));
        begin(Operation::read);
        finish(ReadFile(pipe.value,input.data(),DWORD(input.size()),&transferred,&io));
    }
    void write(std::vector<char> bytes) {
        deferred = false;
        expires = Clock::now()+std::chrono::seconds(3);
        output = std::move(bytes);
        begin(Operation::write);
        finish(WriteFile(pipe.value,output.data(),DWORD(output.size()),&transferred,&io));
    }
};
Server::Server() {
    // The logon SID receives only data/attributes/synchronization rights.
    const std::wstring sddl = L"D:P(A;;0x00100183;;;"+local().logon+L")";
    PSECURITY_DESCRIPTOR raw{};
    winCheck(ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(),SDDL_REVISION_1,&raw,nullptr)!=FALSE,"pipe security");
    const std::unique_ptr<void,decltype(&LocalFree)> memory(raw,LocalFree);
    SECURITY_ATTRIBUTES attributes{sizeof(attributes),raw,FALSE};
    // One first-instance endpoint per slot. A shared multi-instance name would
    // need to grant FILE_CREATE_PIPE_INSTANCE to the same logon as the clients.
    for (unsigned i=0;i<slots_.size();++i) {
        const auto pipe = CreateNamedPipeW(pipeName(i).c_str(),PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED |
            FILE_FLAG_FIRST_PIPE_INSTANCE,PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS,
            1,4096,4096,0,&attributes);
        winCheck(pipe!=INVALID_HANDLE_VALUE,"create PaperEngine pipe");
        slots_[i] = std::make_unique<Slot>(pipe);
    }
}
Server::~Server() = default;
unsigned Server::handles(HANDLE* out) const {
    for (const auto& slot : slots_) *out++ = slot->event.value;
    return static_cast<unsigned>(slots_.size());
}
void Server::pump(const Dispatch& dispatch) {
    for (unsigned i=0;i<slots_.size();++i) {
        auto& slot = *slots_[i];
        // Limit work per dispatch so a busy client cannot starve renderer deadlines.
        if (WaitForSingleObject(slot.event.value,0)!=WAIT_OBJECT_0) {
            if (Clock::now()>=slot.expires) slot.listen();
            continue;
        }
        if (slot.pending) {
            slot.error = GetOverlappedResult(slot.pipe.value,&slot.io,&slot.transferred,FALSE) ? ERROR_SUCCESS : GetLastError();
            if (slot.error==ERROR_IO_INCOMPLETE) continue;
            slot.pending = false;
        }
        try {
            if (slot.error!=ERROR_SUCCESS) { slot.listen(); continue; }
            switch (slot.operation) {
            case Slot::Operation::connect:
                if (verifiedPeer(slot.pipe.value,true,slot.writer)) slot.read(); else slot.listen();
                break;
            case Slot::Operation::read: {
                if (slot.deferred || !slot.transferred) { slot.listen(); break; }
                const auto payload = decode(slot.input.data(),slot.transferred);
                auto response = dispatch({i,slot.connection,slot.writer,payload});
                if (response) slot.write(encode(*response)); else slot.read(true);
                break;
            }
            case Slot::Operation::write:
                if (slot.transferred!=slot.output.size()) slot.listen();
                else if (!slot.queued.empty()) slot.write(std::exchange(slot.queued,{}));
                else slot.read();
                break;
            }
        } catch (...) { slot.listen(); }
    }
}
void Server::reply(const Request& request,const json::JsonObject& response) {
    auto& slot = *slots_.at(request.slot);
    if (slot.connection!=request.connection) return;
    auto bytes = encode(response);
    if (slot.operation==Slot::Operation::write) { slot.queued = std::move(bytes); return; }
    slot.cancel();
    slot.write(std::move(bytes));
}
DWORD Server::timeout() const {
    auto next = Time::max();
    for (const auto& slot : slots_) next = std::min(next,slot->expires);
    if (next==Time::max()) return INFINITE;
    return DWORD(std::clamp<int64_t>(std::chrono::ceil<std::chrono::milliseconds>(next-Clock::now()).count(),0,5000));
}
}
