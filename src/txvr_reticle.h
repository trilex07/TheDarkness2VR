#pragma once
#include <cstdint>
namespace txvr {
struct Reticle {
    unsigned size=1,brightness=1,color=0;
    float scale() const {
        constexpr float values[]={.78f,1.f,1.25f,1.55f};
        return values[size<4?size:1];
    }
    // BGRA pixels for a 16x16 premultiplied-alpha texture.
    std::uint32_t pixel(int x,int y) const {
        const float dx=x-7.5f,dy=y-7.5f,d=dx*dx+dy*dy;
        if(d>49.f)return 0;
        constexpr std::uint32_t colors[][2]={{0xff3020,0xffaba0},{0x20ff50,0xafffcc},{0x28cfff,0xbfefff},{0xffcc00,0xfff6aa}};
        const auto rgb=colors[color<4?color:0][d<=16.f];
        if(brightness==0)return 0xff000000u|((rgb>>1)&0x7f7f7f);
        if(brightness==2 && d<=16.f)return 0xffffffffu;
        return 0xff000000u|rgb;
    }
};
}
