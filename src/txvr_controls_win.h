#pragma once
#include "txvr_controls.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>

namespace txvr::controls {
enum class File { Profile, KF3Decision };
inline bool path(File which,wchar_t (&dir)[MAX_PATH],wchar_t (&dest)[MAX_PATH]){
    wchar_t root[MAX_PATH]{};size_t n=0;
    if(_wgetenv_s(&n,root,MAX_PATH,L"LOCALAPPDATA") || !n || !root[0] || n>MAX_PATH-64)return false;
    swprintf_s(dir,L"%ls\\TrilexVRCore",root);
    swprintf_s(dest,L"%ls\\%ls",dir,which==File::Profile?L"Controls.txt":L"UseControls.KF3.txt");
    return true;
}
inline bool write(File which,const char* text){
    wchar_t dir[MAX_PATH]{},dest[MAX_PATH]{},temp[MAX_PATH]{};
    if(!path(which,dir,dest) || (!CreateDirectoryW(dir,nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS))return false;
    if(!GetTempFileNameW(dir,L"txc",0,temp))return false;
    const auto h=CreateFileW(temp,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    DWORD written=0;
    const auto size=static_cast<DWORD>(std::string_view(text).size());
    bool ok=h!=INVALID_HANDLE_VALUE && WriteFile(h,text,size,&written,nullptr) && written==size;
    if(h!=INVALID_HANDLE_VALUE && !CloseHandle(h))ok=false;
    if(ok)ok=MoveFileExW(temp,dest,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
    if(!ok)DeleteFileW(temp);
    return ok;
}
inline std::optional<Layout> offer(){
    wchar_t dir[MAX_PATH]{},dest[MAX_PATH]{};
    if(!path(File::KF3Decision,dir,dest) || GetFileAttributesW(dest)!=INVALID_FILE_ATTRIBUTES ||
       (GetLastError()!=ERROR_FILE_NOT_FOUND && GetLastError()!=ERROR_PATH_NOT_FOUND))return {};
    if(!path(File::Profile,dir,dest))return {};
    FILE* f=nullptr;
    if(_wfopen_s(&f,dest,L"rb") || !f)return {};
    char bytes[8]{};
    const size_t n=fread(bytes,1,sizeof bytes,f);
    const bool ok=!ferror(f);
    fclose(f);
    return ok?parse({bytes,n}):std::nullopt;
}
}
