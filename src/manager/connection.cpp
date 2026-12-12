#include "connection.hpp"
#include <utility>

namespace paper::manager {
namespace {
struct Apartment {
    Apartment() { winrt::init_apartment(winrt::apartment_type::multi_threaded); }
    ~Apartment() { winrt::uninit_apartment(); }
};
}
Connection::Connection(HWND window) : window_(window) {
    winCheck(stop_.value && wake_.value,"IPC worker events");
    watcher_ = std::jthread([this] { watch(); });
}
Connection::~Connection() {
    SetEvent(stop_.value);
    if (watcher_.joinable()) watcher_.join();
    if (command_.joinable()) command_.join();
}
void Connection::reconnect() { SetEvent(wake_.value); }
bool Connection::starting() {
#ifdef PAPER_PORTABLE
    if (!control::startSibling(L"PaperEngine.exe",L"--desktop")) return false;
#else
    if (!control::startSibling(L"PaperEngine.exe")) return false;
#endif
    reconnect();
    return true;
}
void Connection::post(Update::Kind kind,std::wstring data) {
    {
        std::lock_guard lock(mutex_);
        if (kind==Update::Kind::state || kind==Update::Kind::topology)
            std::erase_if(updates_,[kind](const Update& update) { return update.kind==kind; });
        updates_.push_back({kind,std::move(data)});
    }
    PostMessageW(window_,connectionMessage,0,0);
}
std::vector<Connection::Update> Connection::take() {
    std::lock_guard lock(mutex_);
    return std::exchange(updates_,{});
}
void Connection::watch() {
    try {
        Apartment apartment;
        HANDLE events[]{stop_.value,wake_.value,ready_.value};
        for (;;) {
            const auto wake = WaitForMultipleObjects(ready_.value ? 3 : 2,events,FALSE,INFINITE);
            if (wake!=WAIT_OBJECT_0+1 && wake!=WAIT_OBJECT_0+2) break;
            try {
                std::unique_ptr<control::Client> client;
                // A user-triggered start can race the runtime's initial pipe creation.
                for (int attempt=0; !client; ++attempt) {
                    try { client = std::make_unique<control::Client>(stop_.value); }
                    catch (...) {
                        if (attempt==5 || WaitForSingleObject(stop_.value,125)==WAIT_OBJECT_0) throw;
                    }
                }
                auto hello = control::message(L"Hello",control::uuid());
                client->send(hello);
                auto state = client->receive();
                if (state.GetNamedString(L"type")!=L"Hello") throw std::runtime_error("incompatible control protocol");
                double topology = -1;
                for (;;) {
                    post(Update::Kind::state,std::wstring(state.Stringify()));
                    if (state.GetNamedString(L"type")==L"Stopping") return;
                    const auto nextVersion = state.GetNamedNumber(L"topologyVersion");
                    if (topology!=nextVersion) {
                        json::JsonArray views;
                        double cursor = 0;
                        while (cursor>=0) {
                            auto request = control::message(L"GetTopology",control::uuid());
                            request.SetNamedValue(L"topologyVersion",json::JsonValue::CreateNumberValue(nextVersion));
                            request.SetNamedValue(L"cursor",json::JsonValue::CreateNumberValue(cursor));
                            client->send(request);
                            auto page = client->receive();
                            if (page.GetNamedString(L"type")!=L"Topology") break;
                            for (auto row : page.GetNamedArray(L"views")) views.Append(row);
                            cursor = page.GetNamedNumber(L"next");
                        }
                        if (cursor<0) {
                            topology = nextVersion;
                            post(Update::Kind::topology,std::wstring(views.Stringify()));
                        }
                    }
                    auto request = control::message(L"WatchState",control::uuid());
                    request.SetNamedValue(L"instanceId",state.GetNamedValue(L"instanceId"));
                    request.SetNamedValue(L"afterSeq",state.GetNamedValue(L"stateSeq"));
                    client->send(request);
                    state = client->receive(true);
                }
            } catch (...) {
                if (WaitForSingleObject(stop_.value,0)==WAIT_OBJECT_0) return;
                post(Update::Kind::state,L"");
            }
        }
    } catch (...) { post(Update::Kind::state,L""); }
}
bool Connection::send(const json::JsonObject& input) {
    {
        std::lock_guard lock(mutex_);
        if (busy_) return false;
        busy_ = true;
    }
    command_ = std::jthread([this,data=std::wstring(input.Stringify())] {
        Update::Kind kind = Update::Kind::reply;
        std::wstring body;
        try {
            Apartment apartment;
            const auto request = json::JsonObject::Parse(data);
            const auto requestId = request.GetNamedString(L"requestId");
            control::Client client(stop_.value);
            client.send(request);
            auto answer = client.receive();
            if (answer.GetNamedString(L"requestId")!=requestId) throw std::runtime_error("unexpected response ID");
            if (answer.GetNamedString(L"type")==L"Accepted" && request.GetNamedString(L"type")==L"ApplySelection") {
                post(Update::Kind::queued,L"");
                answer = client.receive();
                if (answer.GetNamedString(L"requestId")!=requestId) throw std::runtime_error("unexpected result ID");
            }
            body = answer.Stringify();
        } catch (const std::exception& error) {
            kind = Update::Kind::error;
            body = winrt::to_hstring(error.what());
        } catch (...) {
            kind = Update::Kind::error;
            body = L"Die Runtime hat keine gültige Antwort geliefert.";
        }
        {
            std::lock_guard lock(mutex_);
            busy_ = false;
        }
        post(kind,std::move(body));
    });
    return true;
}
}
