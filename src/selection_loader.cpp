#include "selection_loader.hpp"
#include <winrt/base.h>
#include <utility>

namespace paper {
SelectionLoader::SelectionLoader(const Settings& settings, HWND window) : settings_(settings), window_(window) {}
SelectionLoader::~SelectionLoader() {
    if (!worker_.joinable()) return;
    worker_.request_stop();
    CancelSynchronousIo(worker_.native_handle());
    worker_.join();
}
void SelectionLoader::request(uint64_t id, const ValidatedSpec& spec, const Source& source, size_t bytes,
                              std::function<std::wstring()> document) {
    PreparedAsset clip;
    if (const auto* active = std::get_if<Clip>(&source)) clip = active->asset;
    {
        std::lock_guard lock(mutex_);
        waiting_ = Request{id,spec,std::move(clip),bytes,std::move(document)};
    }
    if (!worker_.joinable()) worker_ = std::jthread([this](std::stop_token stop) { run(stop); });
    changed_.notify_one();
}
std::optional<SelectionLoader::Result> SelectionLoader::take() {
    std::lock_guard lock(mutex_);
    return std::exchange(ready_,{});
}
void SelectionLoader::run(std::stop_token stop) {
    bool initialized = false;
    std::string apartmentError;
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        initialized = true;
    } catch (const winrt::hresult_error& error) {
        apartmentError = winrt::to_string(error.message());
    }
    while (!stop.stop_requested()) {
        std::optional<Request> request;
        {
            std::unique_lock lock(mutex_);
            if (!changed_.wait(lock,stop,[this] { return waiting_.has_value(); })) break;
            if (stop.stop_requested()) break;
            request = std::exchange(waiting_,{});
            ready_.reset();
        }
        const auto start = Clock::now();
        Result result{request->id,{},apartmentError};
        if (initialized) {
            try {
                auto settings = settings_;
                if (request->document) settings.configJson = request->document();
                result.selection = loadSelection(settings,&request->spec,request->asset,request->bytes);
            } catch (const std::exception& error) {
                result.error = error.what();
            }
        }
        result.loadMs = std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        {
            std::lock_guard lock(mutex_);
            if (stop.stop_requested()) break;
            if (waiting_) continue;
            ready_ = std::move(result);
        }
        PostMessageW(window_,selectionReadyMessage,0,0);
    }
    if (initialized) winrt::uninit_apartment();
}
}
