#include "satellite_download.hpp"
#include <windows.h>
#include <winhttp.h>
#include <chrono>
#include <algorithm>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace paper::manager {
namespace {
using Internet=std::unique_ptr<void,decltype(&WinHttpCloseHandle)>;
Internet handle(HINTERNET h) {
    if(!h) throw std::runtime_error("HTTPS-Verbindung zu CelesTrak fehlgeschlagen.");
    return Internet(h,WinHttpCloseHandle);
}
bool recent(const std::filesystem::path& file,std::chrono::minutes interval) {
    std::error_code ec;
    auto stamp=std::filesystem::last_write_time(file,ec);
    return !ec && std::filesystem::file_time_type::clock::now()-stamp<interval;
}
std::string download(const sat::Feed& feed) {
    auto session=handle(WinHttpOpen(L"PaperEngine/" PAPER_VERSION_W L" satellite catalog",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!WinHttpSetTimeouts(session.get(),5000,5000,5000,8000)) throw std::runtime_error("HTTPS timeout setup failed");
    auto host=handle(WinHttpConnect(session.get(),L"celestrak.org",INTERNET_DEFAULT_HTTPS_PORT,0));
    const auto path=std::wstring(L"/NORAD/elements/gp.php?")+feed.query+L"&FORMAT=CSV";
    auto request=handle(WinHttpOpenRequest(host.get(),L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
    DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER, decompress=WINHTTP_DECOMPRESSION_FLAG_GZIP;
    if(!WinHttpSetOption(request.get(),WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof(redirect)) ||
       !WinHttpSetOption(request.get(),WINHTTP_OPTION_DECOMPRESSION,&decompress,sizeof(decompress)) ||
       !WinHttpSendRequest(request.get(),WINHTTP_NO_ADDITIONAL_HEADERS,0,nullptr,0,0,0) ||
       !WinHttpReceiveResponse(request.get(),nullptr)) throw std::runtime_error("CelesTrak ist nicht erreichbar.");
    DWORD status{},n=sizeof(status);
    if(!WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&status,&n,WINHTTP_NO_HEADER_INDEX) || status!=200)
        throw std::runtime_error("CelesTrak HTTP "+std::to_string(status));
    std::string bytes;
    char chunk[8192];
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(25);
    do {
        if(std::chrono::steady_clock::now()>deadline || !WinHttpReadData(request.get(),chunk,sizeof(chunk),&n))
            throw std::runtime_error("Download unterbrochen.");
        if(bytes.size()+n>sat::byteLimit) throw std::runtime_error("GP-Datei zu gross.");
        bytes.append(chunk,n);
    } while(n);
    return bytes;
}
void stamp(const std::filesystem::path& path) {
    std::ofstream out(path,std::ios::trunc);
    if(!out) throw std::runtime_error("Satellitencache nicht beschreibbar.");
}
}
std::wstring refreshSatelliteGroup(sat::Group group,const std::filesystem::path& root) {
    using namespace std::chrono_literals;
    if(group==sat::Group::off) return L"Zuerst eine Gruppe auswählen.";
    std::filesystem::create_directories(root);
    const auto backoff=root/"provider-error";
    if(recent(backoff,15min)) return L"CelesTrak-Pause nach Fehler · nach 15 Minuten erneut versuchen.";
    unsigned updated=0;
    for(const auto& feed:sat::feeds()) {
        if(!sat::includes(group,feed.family)) continue;
        const auto dest=root/feed.file;
        const auto attempt=root/(std::string(feed.file)+".attempt");
        if(recent(dest,120min) || recent(attempt,120min)) continue;
        stamp(attempt);
        auto tmp=dest;
        tmp+=L".tmp";
        try {
            auto bytes=download(feed);
            const auto checked=sat::parse(bytes,feed.family);
            if(feed.family==sat::Family::stations &&
                std::ranges::none_of(checked,[](const auto& s){return s.elements.norad==sat::issId;}))
                throw std::runtime_error("ISS fehlt in der Stationsantwort.");
            std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
            out.write(bytes.data(),std::streamsize(bytes.size()));out.close();
            if(!out || !MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
                throw std::runtime_error("Satellitencache konnte nicht gespeichert werden.");
        } catch(...) {
            std::error_code ec;std::filesystem::remove(tmp,ec);stamp(backoff);throw;
        }
        ++updated;
    }
    return updated ? L"Bahndaten aktualisiert." : L"Lokaler Stand · frühester neuer Abruf nach zwei Stunden.";
}
}
