#pragma once
#include "control/pipe.hpp"
#include <mutex>
#include <thread>

namespace paper::manager {
inline constexpr UINT connectionMessage = WM_APP+3;
class Connection {
public:
    struct Update {
        enum class Kind { state, reply, topology, error, queued } kind;
        std::wstring text;
    };
    explicit Connection(HWND);
    ~Connection();
    void reconnect();
    bool send(const json::JsonObject&);
    bool starting();
    std::vector<Update> take();
private:
    HWND window_;
    Handle stop_{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
    Handle wake_{CreateEventW(nullptr,FALSE,TRUE,nullptr)};
    Handle ready_{control::readyEvent()};
    std::mutex mutex_;
    std::vector<Update> updates_;
    std::jthread watcher_, command_;
    bool busy_{};
    void post(Update::Kind,std::wstring);
    void watch();
};
}
