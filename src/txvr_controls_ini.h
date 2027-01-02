#pragma once
#include "txvr_controls.h"
#include <windows.h>
#include <cwchar>

namespace txvr::controls {
// The host owns the settings file and serializes writers. Stage both keys
// beside the original so a failed import never leaves a half-applied layout.
inline bool saveLayout(const wchar_t* path,const wchar_t* section,Layout layout){
    if(!path || !section || !*section || wcslen(path)>=MAX_PATH)return false;
    const auto slash=wcsrchr(path,L'\\');
    if(!slash || slash-path>=MAX_PATH-16)return false;
    wchar_t dir[MAX_PATH]{},tmp[MAX_PATH]{};
    wmemcpy(dir,path,slash-path+1);
    const auto attr=GetFileAttributesW(path);
    const bool exists=attr!=INVALID_FILE_ATTRIBUTES;
    if(exists ? (attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_READONLY|FILE_ATTRIBUTE_REPARSE_POINT))!=0
              : GetLastError()!=ERROR_FILE_NOT_FOUND)return false;
    if(!GetTempFileNameW(dir,L"txl",0,tmp))return false;
    const bool ok=(!exists || CopyFileW(path,tmp,FALSE)) &&
        WritePrivateProfileStringW(section,L"LeftHanded",layout.left?L"1":L"0",tmp) &&
        WritePrivateProfileStringW(section,L"SwapSticks",layout.swap?L"1":L"0",tmp) &&
        GetPrivateProfileIntW(section,L"LeftHanded",2,tmp)==unsigned(layout.left) &&
        GetPrivateProfileIntW(section,L"SwapSticks",2,tmp)==unsigned(layout.swap) &&
        MoveFileExW(tmp,path,MOVEFILE_WRITE_THROUGH|(exists?MOVEFILE_REPLACE_EXISTING:0));
    if(!ok)DeleteFileW(tmp);
    return ok;
}
}
