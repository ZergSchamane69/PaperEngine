#include "satellite_dialog.hpp"
#include "satellite_download.hpp"
#include "time_controls.h"
#include <winrt/base.h>
#include <algorithm>
#include <cwctype>
#include <format>
#include <future>

namespace paper::manager {
namespace {
struct Dialog {
    SatelliteChoice choice;
    sat::Catalog catalog;
    std::future<std::wstring> fetch;
    std::filesystem::path root=sat::cacheRoot();
    HWND window{};
    int group() const {return int(SendDlgItemMessageW(window,IDC_SAT_GROUP,CB_GETCURSEL,0,0));}
    int selected() const {
        const auto row=SendDlgItemMessageW(window,IDC_SAT_LIST,LB_GETCURSEL,0,0);
        return row==LB_ERR ? 0 : int(SendDlgItemMessageW(window,IDC_SAT_LIST,LB_GETITEMDATA,row,0));
    }
    void list() {
        wchar_t search[97]{};
        GetDlgItemTextW(window,IDC_SAT_SEARCH,search,97);
        std::wstring query=search;
        const auto lower=[](wchar_t c){return wchar_t(std::towlower(c));};
        std::ranges::transform(query,query.begin(),lower);
        const auto box=GetDlgItem(window,IDC_SAT_LIST);
        const int before=selected();
        SendMessageW(box,LB_RESETCONTENT,0,0);
        int target=0;
        for(const auto& s:catalog.entries) {
            auto line=std::wstring(winrt::to_hstring(s.elements.name))+L"   ·   "+std::to_wstring(s.elements.norad);
            auto key=line;
            std::ranges::transform(key,key.begin(),lower);
            if(key.find(query)==key.npos) continue;
            const auto idx=SendMessageW(box,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(line.c_str()));
            SendMessageW(box,LB_SETITEMDATA,idx,s.elements.norad);
            if(s.elements.norad==(before ? before : choice.norad)) target=int(idx);
        }
        SendMessageW(box,LB_SETCURSEL,target,0);
        EnableWindow(GetDlgItem(window,IDOK),selected()!=0);
    }
    void reload() {
        auto g=sat::Group(group());
        catalog=sat::load(g,root);
        std::wstring note;
        for(auto& f:sat::feeds()) if(sat::includes(g,f.family)) {
            std::error_code ec;
            const auto time=std::filesystem::last_write_time(root/f.file,ec);
            if(!note.empty()) note+=L"\r\n";
            note+=f.label;
            note+=ec ? L" · noch kein lokaler Abruf" : std::format(L" · Abruf {:%F %R} UTC",
                std::chrono::floor<std::chrono::minutes>(std::chrono::clock_cast<std::chrono::system_clock>(time)));
        }
        if(!catalog.warning.empty()) note+=L"\r\nUngültiger Cache · erneut aktualisieren.";
        SetDlgItemTextW(window,IDC_SAT_STAMP,note.c_str());list();
        EnableWindow(GetDlgItem(window,IDC_SAT_REFRESH),g!=sat::Group::off && !fetch.valid());
    }
    void complete(bool focus) {
        choice.group=group();choice.norad=focus ? selected() : 0;
        // An update can also have completed in an earlier, cancelled dialog.
        for(const auto& feed:sat::feeds()) if(sat::includes(sat::Group(choice.group),feed.family)) {
            std::error_code ec;
            const auto time=std::filesystem::last_write_time(root/feed.file,ec);
            if(!ec) {
                const auto stamp=std::chrono::floor<std::chrono::seconds>(std::chrono::clock_cast<std::chrono::system_clock>(time));
                choice.revision=std::max(choice.revision,int(stamp.time_since_epoch().count()%2147483647));
            }
        }
        choice.orbit=IsDlgButtonChecked(window,IDC_SAT_ORBIT)==BST_CHECKED;
        const auto mode=SendDlgItemMessageW(window,IDC_SAT_TIME,CB_GETCURSEL,0,0);
        choice.present=focus && mode==1;
        if(focus && mode==2) if(auto s=catalog.find(choice.norad)) choice.epoch=s->elements.epoch;
        EndDialog(window,IDOK);
    }
    INT_PTR message(UINT msg,WPARAM wp) {
        if(msg==WM_INITDIALOG) {
            for(auto s:{L"Aus",L"Nur ISS",L"Raumstationen",L"GPS und Galileo",L"Starlink-Auswahl",L"Alle geladenen"})
                SendDlgItemMessageW(window,IDC_SAT_GROUP,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s));
            for(auto s:{L"Simulationszeit behalten",L"Echtzeit",L"Bei Elementepoche pausieren"})
                SendDlgItemMessageW(window,IDC_SAT_TIME,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s));
            SendDlgItemMessageW(window,IDC_SAT_TIME,CB_SETCURSEL,choice.group ? 0 : 1,0);
            SendDlgItemMessageW(window,IDC_SAT_GROUP,CB_SETCURSEL,choice.group ? choice.group : 1,0);
            CheckDlgButton(window,IDC_SAT_ORBIT,choice.orbit ? BST_CHECKED : BST_UNCHECKED);
            reload();return TRUE;
        }
        if(msg==WM_TIMER && fetch.valid() && fetch.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            KillTimer(window,1);
            auto status=fetch.get();
            EnableWindow(GetDlgItem(window,IDC_SAT_GROUP),TRUE);
            reload();SetDlgItemTextW(window,IDC_SAT_STATUS,status.c_str());return TRUE;
        }
        if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)) {
            if(!fetch.valid()) EndDialog(window,IDCANCEL);
            return TRUE;
        }
        if(msg!=WM_COMMAND) return FALSE;
        const int id=LOWORD(wp),code=HIWORD(wp);
        if(id==IDC_SAT_GROUP && code==CBN_SELCHANGE) {reload();SetDlgItemTextW(window,IDC_SAT_STATUS,L"");}
        else if(id==IDC_SAT_SEARCH && code==EN_CHANGE) list();
        else if(id==IDC_SAT_REFRESH && !fetch.valid()) {
            const auto g=sat::Group(group());
            fetch=std::async(std::launch::async,[g,root=root]{
                try {return refreshSatelliteGroup(g,root);}
                catch(const std::exception& e){return std::wstring(winrt::to_hstring(e.what()));}
            });
            EnableWindow(GetDlgItem(window,IDC_SAT_GROUP),FALSE);
            EnableWindow(GetDlgItem(window,IDC_SAT_REFRESH),FALSE);
            SetDlgItemTextW(window,IDC_SAT_STATUS,L"Lade Bahnelemente von CelesTrak …");
            SetTimer(window,1,100,nullptr);
        } else if(!fetch.valid() && (id==IDOK || (id==IDC_SAT_LIST && code==LBN_DBLCLK))) {
            if(selected()) complete(true);
        } else if(id==IDC_SAT_SHOW && !fetch.valid()) complete(false);
        return TRUE;
    }
};
INT_PTR CALLBACK procedure(HWND w,UINT msg,WPARAM wp,LPARAM lp) noexcept {
    auto* dialog=reinterpret_cast<Dialog*>(GetWindowLongPtrW(w,DWLP_USER));
    if(msg==WM_INITDIALOG) {
        dialog=reinterpret_cast<Dialog*>(lp);dialog->window=w;SetWindowLongPtrW(w,DWLP_USER,lp);
    }
    try{return dialog ? dialog->message(msg,wp) : FALSE;}
    catch(...) {SetDlgItemTextW(w,IDC_SAT_STATUS,L"Satellitendaten konnten nicht geöffnet werden.");return TRUE;}
}
}
std::optional<SatelliteChoice> chooseSatellite(HWND parent,const GeneratorParams& p) {
    Dialog dlg;
    dlg.choice={p.satelliteGroup,p.focusSatellite,p.satelliteRevision,p.satelliteOrbit};
    if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_SATELLITES),parent,
        procedure,reinterpret_cast<LPARAM>(&dlg))!=IDOK) return {};
    return dlg.choice;
}
}
