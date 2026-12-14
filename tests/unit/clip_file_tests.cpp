#include "engine/clip.hpp"
#include <winrt/base.h>
#include <iostream>

int wmain(int argc, wchar_t** argv) {
    if (argc!=3) return 2;
    const auto mode=std::wstring_view(argv[2]);
    winrt::init_apartment();
    int result=1;
    try {
        auto clip=paper::loadClip(argv[1],8192,mode==L"limit" ? 1 : 8192);
        if (mode==L"ok" && clip->cells.size()==16 && clip->ends.size()==2) result=0;
    } catch (const winrt::hresult_error& e) {
        if (mode==L"bad") result=0;
        else std::wcerr << e.message().c_str() << L'\n';
    } catch (const std::exception& e) {
        if (mode!=L"ok") result=0;
        else std::cerr << e.what() << '\n';
    }
    winrt::uninit_apartment();
    return result;
}
