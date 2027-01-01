#pragma once
#include <cmath>
#include <cstdint>

namespace txvr::wrist {
enum class Side { Off, Left, Right };
struct Point {float x=0,y=0,z=0;};
inline float dot(Point p,Point q){return p.x*q.x+p.y*q.y+p.z*q.z;}
struct Glance {
    bool visible=false,pending=false;
    Side side=Side::Off;
    std::uint64_t since=0,last=0;
    void reset(){*this={};}
    // All vectors in the same space. Do not retain visibility on loss of tracking.
    bool update(Side choice,std::uint64_t now,Point toWatch,Point look,Point normal){
        if(choice!=side || now<last || now-last>150)reset();
        const float distance=std::sqrt(dot(toWatch,toWatch));
        const float align=dot(look,toWatch),face=-dot(normal,toWatch);
        if((choice!=Side::Left && choice!=Side::Right) ||
           !(std::fabs(dot(look,look)-1)<.01f && std::fabs(dot(normal,normal)-1)<.01f &&
             distance>=.18f && distance<=.85f && align>=distance*(visible?.80f:.90f) &&
             face>=distance*(visible?.42f:.65f))){reset();return false;}
        side=choice;last=now;
        if(!pending){since=now;pending=true;}
        visible=now-since>=120;
        return visible;
    }
};
struct Ammo {
    int rounds=-1,reserve=-1,capacity=-1;
    bool valid()const{return rounds>=0 && rounds<=999 && reserve>=0 && reserve<=9999;}
    bool operator==(const Ammo& b)const{return rounds==b.rounds && reserve==b.reserve && capacity==b.capacity;}
};
struct Status {
    int health=-1;
    Ammo gun[2]{}; // main, secondary
    bool hasHealth()const{return health>=0 && health<=10000;}
    bool any()const{return hasHealth() || gun[0].valid() || gun[1].valid();}
    bool operator==(const Status& b)const{return health==b.health && gun[0]==b.gun[0] && gun[1]==b.gun[1];}
};
constexpr int size=256;
// Premultiplied BGRA, transparent corners. Only redraw when the snapshot changes.
inline void paint(std::uint32_t* pixels,const Status& s) {
    using Color=std::uint32_t;
    constexpr Color white=0xfff3f8fbu,red=0xffff6064u,cyan=0xff5fe6d7u,muted=0xffadc3d4u;
    auto rect=[&](int x,int y,int w,int h,Color c) {
        for(int j=y;j<y+h;++j)for(int i=x;i<x+w;++i)pixels[j*size+i]=c;
    };
    rect(0,0,size,size,0);
    for(int y=0;y<size;++y)for(int x=0;x<size;++x){
        int a=std::abs(2*x-255)-201,b=std::abs(2*y-255)-201;
        a=a>0?a:0;b=b>0?b:0;
        const int r=a*a+b*b;
        if(r<54*54)pixels[y*size+x]=r>=48*48?0xff41677du:0xf00c1924u;
    }
    auto number=[&](int n,int end,int y,int u,Color c){
        constexpr int mask[]={63,6,91,79,102,109,125,7,127,111};
        do {
            const int bits=mask[n%10],x=end-5*u;
            for(int i=0;i<3;++i)if(bits&(i==0?1:i==1?64:8))rect(x,y+i*4*u,5*u,u,c);
            for(int i=0;i<2;++i){
                if(bits&(i?16:32))rect(x,y+i*4*u,u,5*u,c);
                if(bits&(i?4:2))rect(x+4*u,y+i*4*u,u,5*u,c);
            }
            n/=10;end-=6*u;
        }while(n);
    };
    rect(20,46,36,12,red);rect(32,34,12,36,red);
    if(s.hasHealth())number(s.health,228,25,6,white);
    else rect(193,49,35,6,muted);
    rect(18,97,220,2,0xff385669u);
    for(int h=0;h<2;++h){
        const int y=113+67*h;
        const auto& a=s.gun[h];
        const Color ink=h?muted:cyan;
        for(int i=0;i<=h;++i){
            const int x=20+i*13;
            rect(x+2,y+7,6,4,ink);rect(x,y+11,10,19,ink);rect(x,y+32,10,4,ink);
        }
        if(!a.valid()){rect(196,y+17,30,4,0xff597080u);continue;}
        const bool known=a.capacity>=a.rounds && a.capacity>0 && a.capacity<=999;
        const Color c=(!a.rounds || (known && 4*a.rounds<=a.capacity))?0xffffa757u:ink;
        number(a.rounds,122,y,4,c);
        for(int i=0;i<26;++i)rect(144-i/3,y+6+i,3,1,muted);
        number(a.reserve,228,y+5,3,white);
        if(known){
            rect(20,y+46,208,5,0xff294453u);
            rect(20,y+46,(208*a.rounds+a.capacity/2)/a.capacity,5,c);
        }
    }
}
}
