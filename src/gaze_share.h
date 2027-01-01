#pragma once
#include "txvr_eye_profile.h"

namespace d2vr_trim {
// Export the two angular offsets only. A missing calibration is not a request
// to clear a different game's settings. The explicit Reset action writes 0,0.
inline bool share(const char* ini,Device device,bool reset){
    const auto key=txeye::modelKey(device);
    if(!key)return false;
    char pair[32]="0,0";
    if(!reset){
        if(!ini || !*ini)return false;
        const DWORD length=GetPrivateProfileStringA(section(device),"Calibration","",pair,sizeof pair,ini);
        if(!length || length>=sizeof pair-1 || (!txeye::Correction::parse(pair).enabled && strcmp(pair,"0,0")))return false;
    }
    wchar_t root[MAX_PATH]{},folder[MAX_PATH]{},file[MAX_PATH]{},temp[MAX_PATH]{};
    size_t n=0;
    if(_wgetenv_s(&n,root,MAX_PATH,L"LOCALAPPDATA") || !n || !root[0] || n>MAX_PATH-56)return false;
    swprintf_s(folder,L"%ls\\TrilexVRCore",root);
    swprintf_s(file,L"%ls\\Gaze.%ls.txt",folder,key);
    if(!CreateDirectoryW(folder,nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    if(!GetTempFileNameW(folder,L"txg",0,temp))return false;
    const auto handle=CreateFileW(temp,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    DWORD written=0;
    const auto length=DWORD(strlen(pair));
    bool ok=handle!=INVALID_HANDLE_VALUE && WriteFile(handle,pair,length,&written,nullptr) && written==length;
    if(handle!=INVALID_HANDLE_VALUE && !CloseHandle(handle))ok=false;
    if(ok)ok=MoveFileExW(temp,file,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
    if(!ok)DeleteFileW(temp);
    return ok;
}
}
