#pragma once
#include "txvr_controls_win.h"
#include <string>

namespace txvr::controls {
// For hosts that own their settings writer. A positive decision must follow
// the host save. Never copy a foreign INI or write a game's defaults here.
class LocalProfile {
    std::wstring name_,decisions_;
public:
    bool init(const wchar_t* name){
        name_.clear();decisions_.clear();
        wchar_t dir[MAX_PATH]{},file[MAX_PATH]{};
        if(!name || !*name || !path(File::Profile,dir,file))return false;
        name_=name;
        decisions_=std::wstring(dir)+L"\\Controls.ini";
        return true;
    }
    bool available()const{return !name_.empty();}
    std::optional<Layout> pending()const{
        if(!available() || GetPrivateProfileIntW(L"Decisions",name_.c_str(),2,decisions_.c_str())<2)return {};
        wchar_t dir[MAX_PATH]{},file[MAX_PATH]{};
        if(!path(File::Profile,dir,file))return {};
        FILE* fp=nullptr;
        if(_wfopen_s(&fp,file,L"rb") || !fp)return {};
        char bytes[8]{};
        const size_t count=fread(bytes,1,sizeof bytes,fp);
        const bool ok=!ferror(fp);
        fclose(fp);
        return ok?parse({bytes,count}):std::nullopt;
    }
    bool remember(bool use)const{
        return available() && WritePrivateProfileStringW(L"Decisions",name_.c_str(),
            use?L"1":L"0",decisions_.c_str())!=FALSE;
    }
    bool publish(Layout saved,bool* remembered=nullptr)const{
        if(remembered)*remembered=false;
        if(!available() || !write(File::Profile,saved.encode()))return false;
        // A game publishing its own layout should not ask to import it.
        // The layout is already published even when Controls.ini is locked.
        const bool ok=remember(true);
        if(remembered)*remembered=ok;
        return true;
    }
};
}
