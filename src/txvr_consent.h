#pragma once
#include "txvr_eye_profile.h"
#include <atomic>
#if defined(_WIN32) && defined(_MSC_VER)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#pragma comment(lib,"user32.lib")
#endif

namespace txeye::consent {
enum class Choice { Ask,Pending,Local,Shared };
struct Slot {
    std::atomic<Choice> state{Choice::Ask};
#if defined(_WIN32) && defined(_MSC_VER)
    wchar_t file[1100]{},question[640]{};
    HMODULE owner{};
    bool prepare(const wchar_t* game,Device device){
        const auto key=modelKey(device);
        wchar_t root[1024]{};size_t length=0;
        if(!game || !*game || !key || wcslen(game)>40 || wcspbrk(game,L"\\/:*?\"<>|") ||
           _wgetenv_s(&length,root,1024,L"LOCALAPPDATA") || !length || !root[0])return false;
        swprintf_s(file,L"%ls\\TrilexVRCore\\Use.%ls.%ls.txt",root,game,key);
        swprintf_s(question,
            L"%ls  /  %ls\n\nA Trilex VR profile was found on this PC. Use its eye tracking calibration in this game?\n"
            L"No keeps this game's settings. Your choice is saved for this game and headset model.\n\n"
            L"Znaleziono profil Trilex VR na tym komputerze. U\u017cy\u0107 jego kalibracji wzroku w tej grze?\n"
            L"Wybierz Nie, aby zachowa\u0107 ustawienia gry. Zapami\u0119tamy wyb\u00f3r dla tej gry i modelu gogli.",game,key);
        return true;
    }
    Choice read()const{
        FILE* f=nullptr;
        if(_wfopen_s(&f,file,L"rb") || !f)return Choice::Ask;
        const int c=fgetc(f);
        const bool ok=fgetc(f)==EOF && !ferror(f);
        fclose(f);
        return ok && c=='1'?Choice::Shared:ok && c=='0'?Choice::Local:Choice::Ask;
    }
    void answer(int id){
        if(id==IDYES || id==IDNO){
            FILE* f=nullptr;
            if(!_wfopen_s(&f,file,L"wb") && f){
                fputc(id==IDYES?'1':'0',f);
                fclose(f);
            }
        }
        state.store(id==IDYES?Choice::Shared:Choice::Local);
    }
    static DWORD WINAPI run(void* context){
        auto& self=*static_cast<Slot*>(context);
        const auto module=self.owner;
        self.answer(MessageBoxW(nullptr,self.question,L"Trilex VR Core",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION|MB_SETFOREGROUND));
        FreeLibraryAndExitThread(module,0);
    }
    // Never block the frame loop. Only the worker touches the dialog, and a
    // module reference protects its code until the worker has exited.
    void request(const wchar_t* game,Device device){
        Choice idle=Choice::Ask;
        if(!state.compare_exchange_strong(idle,Choice::Pending))return;
        if(!prepare(game,device)){state.store(Choice::Local);return;}
        const auto choice=read();
        if(choice!=Choice::Ask){state.store(choice);return;}
        if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(this),&owner)){
            HANDLE thread=CreateThread(nullptr,0,run,this,0,nullptr);
            if(thread){CloseHandle(thread);return;}
            FreeLibrary(owner);
        }
        state.store(Choice::Local);
    }
#else
    void request(const wchar_t*,Device){}
#endif
};
// A game module has one identity, even after an OpenXR session restart.
inline Slot slots[5];
}
