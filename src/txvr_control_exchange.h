#pragma once
#include "txvr_local_profile.h"
#include "txvr_controls_ini.h"

namespace txvr::controls {
inline std::optional<Layout> pendingChange(const LocalProfile& profile, Layout current){
    auto layout=profile.pending();
    if(layout && *layout==current)return {};
    return layout;
}

// Explicit preview ignores the first-run decision. Never apply a partial record.
inline std::optional<Layout> preview(){
    wchar_t dir[MAX_PATH]{},file[MAX_PATH]{};
    if(!path(File::Profile,dir,file))return {};
    FILE* fp=nullptr;
    if(_wfopen_s(&fp,file,L"rb") || !fp)return {};
    char bytes[8]{};
    const auto count=fread(bytes,1,sizeof bytes,fp);
    const bool ok=!ferror(fp);
    fclose(fp);
    return ok?parse({bytes,count}):std::nullopt;
}
}
