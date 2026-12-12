#pragma once
#include "config.hpp"
#include "platform.hpp"
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace paper {
inline constexpr UINT selectionReadyMessage = WM_APP + 11;
class SelectionLoader {
    struct Request {
        uint64_t id;
        ValidatedSpec spec;
        PreparedAsset asset;
        size_t bytes;
        std::function<std::wstring()> document;
    };
public:
    struct Result {
        uint64_t id;
        std::optional<Selection> selection;
        std::string error;
        double loadMs{};
    };
    SelectionLoader(const Settings&, HWND);
    ~SelectionLoader();
    void request(uint64_t, const ValidatedSpec&, const Source&, size_t bytes, std::function<std::wstring()> document = {});
    std::optional<Result> take();
private:
    const Settings& settings_;
    HWND window_;
    std::mutex mutex_;
    std::condition_variable_any changed_;
    std::optional<Request> waiting_;
    std::optional<Result> ready_;
    std::jthread worker_;
    void run(std::stop_token);
};
}
