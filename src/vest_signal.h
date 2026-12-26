#pragma once
#include <atomic>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cwchar>
namespace trilex_vest {
inline constexpr wchar_t game[]=L"Darkness2";
inline std::atomic<int> power{0}, status{0};
inline std::atomic<bool> running{false};
inline std::atomic<ULONGLONG> pulse{0};
inline wchar_t path[MAX_PATH]{};
inline HMODULE module() noexcept {
 HMODULE m=nullptr;
 GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&power),&m);
 return m;
}
#if __has_include("vest_app.inc")
#include "vest_app.inc"
inline DWORD WINAPI worker(void* arg) noexcept {
 wchar_t dll[MAX_PATH]{};
 DWORD len=GetModuleFileNameW(static_cast<HMODULE>(arg),dll,MAX_PATH);
 auto slash=len && len<MAX_PATH ? wcsrchr(dll,L'\\'):nullptr;
 HMODULE sdk=nullptr;
 if(slash && size_t(slash+1-dll)+34<MAX_PATH && wcscpy_s(slash+1,MAX_PATH-size_t(slash+1-dll),L"TrilexVest\\bhaptics_library.dll")==0)
  sdk=LoadLibraryExW(dll,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(sdk){
#pragma warning(push)
#pragma warning(disable:4191)
  auto init=reinterpret_cast<bool(__cdecl*)(const char*,const char*,const char*)>(GetProcAddress(sdk,"registryAndInit"));
  auto connected=reinterpret_cast<bool(__cdecl*)()>(GetProcAddress(sdk,"wsIsConnected"));
  auto vest=reinterpret_cast<bool(__cdecl*)(int)>(GetProcAddress(sdk,"isbHapticsConnected"));
  auto play=reinterpret_cast<int(__cdecl*)(int,int,int,const int*,int)>(GetProcAddress(sdk,"playDot"));
  auto shutdown=reinterpret_cast<void(__cdecl*)()>(GetProcAddress(sdk,"bHapticsShutdown"));
  auto closeWs=reinterpret_cast<void(__cdecl*)()>(GetProcAddress(sdk,"wsClose"));
#pragma warning(pop)
  if(init&&connected&&vest&&play&&shutdown&&closeWs){
   bool started=false;ULONGLONG poll=0,next=0;
   while(power.load()>0){
    auto now=GetTickCount64();
    if(now>=poll){
     if(!started){started=init(kAppKey,kWorkspace,"");if(!started)shutdown();}
     status=started&&connected()?(vest(0)?3:2):1;
     poll=now+(started?1000:5000);
    }
    auto hit=pulse.exchange(0);
    int level=power.load();
    if(level>0&&status.load()==3&&hit&&now>=next&&GetTickCount64()-hit<400){
     int motors[32]{};for(int i=5;i<=26;i++)if(i%16==5||i%16==6||i%16==9||i%16==10)motors[i]=level;
     if(play(-1,0,85,motors,32)<0)status=2;
     next=now+110;
    }
    Sleep(12);
   }
   if(started){closeWs();shutdown();}
  }
  FreeLibrary(sdk);
 }
 status=power.load() && !sdk?4:0;
 running=false;
 FreeLibraryAndExitThread(static_cast<HMODULE>(arg),0);
}
#endif
inline void start() noexcept {
#if __has_include("vest_app.inc")
 if(running.exchange(true))return;
 HMODULE m=nullptr;
 if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&power),&m)){
  auto thread=CreateThread(nullptr,0,worker,m,0,nullptr);
  if(thread){CloseHandle(thread);return;}
  FreeLibrary(m);
 }
 running=false;
#endif
 status=4;
}
inline int percent(int i) noexcept {return i==1?25:i==2?50:i==3?75:i==4?100:0;}
inline int get() noexcept {
 static const bool once=[](){
  DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",path,MAX_PATH);
  if(n && n+25<MAX_PATH){
   wcscat_s(path,L"\\TrilexVR-Haptics.ini");
   power=percent(static_cast<int>(GetPrivateProfileIntW(game,L"Level",0,path)));
  }else path[0]=0;
  return true;
 }();
 (void)once;
 int value=power.load();
 if(value&&!running.load()&&status.load()!=4)start();
 return value/25;
}
inline void set(int i) noexcept {
 get();power=percent(i);pulse=0;
 if(path[0]){wchar_t v[2]={wchar_t(L'0'+power.load()/25),0};WritePrivateProfileStringW(game,L"Level",v,path);}
 if(power.load()){if(!running.load())start();pulse=GetTickCount64();}
 else status=0;
}
inline void cycle() noexcept {set((get()+1)%5);}
inline const wchar_t* label() noexcept {
 static constexpr const wchar_t* values[]={L"bHaptics: Off",L"bHaptics: 25%",L"bHaptics: 50%",L"bHaptics: 75%",L"bHaptics: 100%"};
 return values[get()];
}
inline void cue(unsigned quietMs=110,bool edge=false) noexcept {
 DWORD saved=GetLastError();
 if(get()){
  static std::atomic<ULONGLONG> last{0};
  auto now=GetTickCount64(),prev=last.load();
  if(edge)prev=last.exchange(now);
  if((!prev||now-prev>=quietMs)&&(edge||last.compare_exchange_strong(prev,now)))pulse=now;
 }
 SetLastError(saved);
}
}
