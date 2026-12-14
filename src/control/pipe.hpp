#pragma once
#include "runtime/json_file.hpp"
#include "runtime/platform.hpp"
#include <array>
#include <functional>
#include <memory>

namespace paper::control {
inline constexpr DWORD maxFrame = 64*1024;
inline constexpr unsigned pipeSlots = 4;
std::wstring uuid();
json::JsonObject message(std::wstring_view type, std::wstring_view request);
std::filesystem::path storeRoot();
bool startSibling(const wchar_t* name,const wchar_t* arguments = nullptr);
HANDLE readyEvent();

class Client {
public:
    explicit Client(HANDLE stop = nullptr);
    ~Client();
    void send(const json::JsonObject&);
    json::JsonObject receive(bool watch = false);
private:
    HANDLE stop_;
    Handle pipe_, event_;
    DWORD wait(OVERLAPPED&, BOOL, DWORD, DWORD timeout);
};

class Server {
    struct Slot;
public:
    struct Request {
        unsigned slot;
        uint64_t connection;
        bool writer;
        json::JsonObject payload;
    };
    using Dispatch = std::function<std::optional<json::JsonObject>(Request)>;
    Server();
    ~Server();
    unsigned handles(HANDLE* out) const;
    void pump(const Dispatch&);
    void reply(const Request&,const json::JsonObject&);
    DWORD timeout() const;
private:
    std::array<std::unique_ptr<Slot>,pipeSlots> slots_;
};
}
