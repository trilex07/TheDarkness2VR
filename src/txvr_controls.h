#pragma once
#include <optional>
#include <string_view>

namespace txvr::controls {
struct Layout {
    bool left=false, swap=false;
    constexpr bool operator==(const Layout& b)const{return left==b.left && swap==b.swap;}
    constexpr const char* encode()const{
        return left?(swap?"TXC1:11":"TXC1:10"):(swap?"TXC1:01":"TXC1:00");
    }
};
inline std::optional<Layout> parse(std::string_view text){
    if(text.size()!=7 || text.substr(0,5)!="TXC1:" || text.find_first_not_of("01",5)!=text.npos)return {};
    return Layout{text[5]=='1',text[6]=='1'};
}
}
