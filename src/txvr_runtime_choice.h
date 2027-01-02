#pragma once
#include <string>
#include <string_view>

namespace txvr::startup {
inline std::wstring_view leaf(std::wstring_view path) {
    const auto i=path.find_last_of(L"/\\");
    return i==path.npos?path:path.substr(i+1);
}
inline bool named(std::wstring_view path,std::wstring_view lower) {
    const auto file=leaf(path);
    if(file.size()!=lower.size())return false;
    for(size_t i=0;i<file.size();++i){
        auto c=file[i];
        if(c>=L'A' && c<=L'Z')c=static_cast<wchar_t>(c+32);
        if(c!=lower[i])return false;
    }
    return true;
}
inline bool desktop(std::wstring_view path,bool x86) {
    return named(path,x86?L"virtualdesktop-openxr-32.json":L"virtualdesktop-openxr.json");
}
inline const wchar_t* process(std::wstring_view path,bool x86) {
    if(named(path,x86?L"steamxr_win32.json":L"steamxr_win64.json"))return L"vrserver.exe";
    if(named(path,x86?L"oculus_openxr_32.json":L"oculus_openxr_64.json"))return L"OculusDash.exe";
    if(desktop(path,x86))return L"VirtualDesktop.Streamer.exe";
    return nullptr;
}
// Only the first attempt may promote a running neighbour ahead of an idle default.
// The Streamer may be open without a headset. Prefer a running compositor.
template<class List>
std::wstring early(const std::wstring& first,bool running,const List& others,bool x86) {
    if(running || !process(first,x86))return {};
    std::wstring streamer;
    for(const auto& item:others){
        if(!item.running || !process(item.manifest,x86))continue;
        if(!desktop(item.manifest,x86))return item.manifest;
        if(streamer.empty())streamer=item.manifest;
    }
    return streamer;
}
}
