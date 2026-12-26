#pragma once
#include <cmath>
#include <cstdint>

namespace d2vr_flash_cursor {
// Full rendered texture, not the XR output allocation or physical HWND. Crop
// is the imageRect actually submitted on the quad, normalized to that texture.
struct Image {
    int width=0,height=0;
    double x=0,y=0,w=0,h=0;
};
struct Movie {
    int width=0,height=0,viewW=0,viewH=0,offsetX=0,offsetY=0;
    float scaleX=0,scaleY=0;
};
struct Point {int x=0,y=0;};
inline bool Valid(const Image& image,const Movie& movie) {
    const double values[]={image.x,image.y,image.w,image.h,movie.scaleX,movie.scaleY};
    for(double value:values)if(!std::isfinite(value))return false;
    if(image.width<=0 || image.height<=0 || image.width>16384 || image.height>16384 ||
       movie.viewW!=image.width || movie.viewH!=image.height ||
       movie.width<=0 || movie.height<=0 || movie.width>16384 || movie.height>16384 ||
       image.x<0 || image.y<0 || image.w<=0 || image.h<=0 ||
       image.x+image.w>1.00000001 || image.y+image.h>1.00000001 ||
       movie.offsetX || movie.offsetY)return false;
    // Only the measured CEDC30 zero-offset full-viewport contract is admitted.
    // A different letterbox/scaling mode needs separate producer evidence.
    return std::fabs(double(movie.scaleX)-double(movie.width)/movie.viewW)<1e-6 &&
           std::fabs(double(movie.scaleY)-double(movie.height)/movie.viewH)<1e-6;
}
// Native 6D56B0 rounds float32 (raw -/+ halfOffset) * scale with floor(v+.5).
// It is not multiplication by the eye-cache size, nor client-to-Flash scaling.
inline Point Convert(Point raw,const Movie& movie) {
    const float x=(float(raw.x)-float(movie.offsetX)*.5f)*movie.scaleX;
    const float y=(float(raw.y)+float(movie.offsetY)*.5f)*movie.scaleY;
    return {int(std::floor(x+.5f)),int(std::floor(y+.5f))};
}
inline bool MapRaw(const Image& image,const Movie& movie,double u,double v,Point& output) {
    if(!Valid(image,movie) || !std::isfinite(u) || !std::isfinite(v) ||
       u<0 || v<0 || u>1 || v>1)return false;
    // Map the displayed crop back to the complete native render viewport.
    // Preserve the native integer-pixel input convention at inclusive edges.
    const double x=(image.x+u*image.w)*image.width;
    const double y=(image.y+v*image.h)*image.height;
    Point raw{int(std::floor(x+.5)),int(std::floor(y+.5))};
    if(raw.x>=image.width)raw.x=image.width-1;
    if(raw.y>=image.height)raw.y=image.height-1;
    output=raw;return true;
}
inline bool Map(const Image& image,const Movie& movie,double u,double v,Point& output) {
    Point raw;if(!MapRaw(image,movie,u,v,raw))return false;
    output=Convert(raw,movie);return true;
}
// What a menu pull does at the ray. Click: mouse click. Accept/Decline: the A or
// B hint of the game's question window. Nothing: a question, but beside both.
enum class Target {Pad,Click,Accept,Decline,Nothing};
// Measured in Confirm.swf (1120x584): OK starts at x=331, Cancel ends at x=790,
// both at y=379, for one to three text lines and for a notice with OK only.
inline Target QuestionTarget(Point p,int width,int height) {
    if(width<=0 || height<=0)return Target::Nothing;
    const double u=double(p.x)/width,v=double(p.y)/height;
    if(!(v>=.60 && v<=.70))return Target::Nothing;
    if(u>=.275 && u<=.45)return Target::Accept;
    if(u>=.55 && u<=.73)return Target::Decline;
    return Target::Nothing;
}
// Trigger -> left mouse button of the movie under the ray. The game reads the
// movie's button mask right after our cursor getter, so the click lands on the
// item the laser shows and not on the item the gamepad focus holds.
// Request side: input thread. Button side: native window thread, once per movie
// update. A press goes only to the movie that was admitted when it began.
struct ClickRequest {uint32_t press=0;bool held=false;};
class MovieClick {
    uintptr_t movie_=0;
    uint32_t seen_=0;
    bool down_=false;
public:
    // pointing: this movie owns the ray now. Returns the wanted button bit.
    bool Update(uintptr_t movie,const ClickRequest& request,bool pointing) {
        const bool fresh=request.press!=seen_;
        if(down_ && movie==movie_) {
            // A press seen by the movie is released on a later update, so a tap
            // shorter than one movie update still gives press and release.
            if(!request.held || fresh || !pointing)down_=false;
            return down_;
        }
        if(!fresh || !pointing || !movie)return false;
        seen_=request.press;movie_=movie;down_=true;return true;
    }
    // Drop a request that no movie took in time; it must not click later.
    void Expire(uint32_t press) {seen_=press;}
};
// Bit zero only. A button the player holds on the real mouse stays theirs.
// A menu covered by a question keeps the bit until it is updated again, so
// remember every movie we pressed. The addresses are only compared.
class MovieButton {
    uintptr_t movies_[8]{};
    unsigned next_=0;
public:
    uint32_t Apply(uintptr_t movie,uint32_t native,bool down) {
        uintptr_t* own=nullptr;
        for(auto& m:movies_)if(m && m==movie)own=&m;
        if(down) {
            if(!(native&1) && !own){movies_[next_]=movie;next_=(next_+1)%8;}
            return native|1;
        }
        if(!own)return native;
        *own=0;return native&~1u;
    }
};
// The main menu opens with no item selected: one step down selects the first,
// up walks through hidden items. Take that step once per game start, unless the
// player moves first. While the laser is on the menu it selects, so wait.
// Two short steps: the menu spends the first one on leaving mouse mode.
class FirstItem {
    uint64_t since_=0,pressed_=0;bool done_=false;
public:
    bool Update(uint64_t now,bool menu,bool player,bool laser) {
        if(pressed_) {
            const uint64_t t=now-pressed_;
            if(t<120)return true;
            if(!menu || player || laser)pressed_=0; // no second step over the player's own choice
            return pressed_ && t>=320 && t<440;
        }
        if(done_)return false;
        if(!menu){since_=0;return false;}
        if(player){done_=true;return false;}
        if(!since_ || laser){since_=now;return false;}
        if(now-since_<800)return false;
        done_=true;pressed_=now;return true;
    }
};
// Production dispatch contract, also used by the CPU actual-body fixture.
// Original is invoked exactly once, even when ownership/math refuses.
template<class Original,class Project> bool Transform(bool enabled,uintptr_t caller,
        uintptr_t movie,int* x,int* y,Original original,Project project) {
    original(movie,x,y);
    if(!enabled || caller!=0xCB727C || !movie || !x || !y)return false;
    Point point;
    if(!project(movie,point))return false;
    *x=point.x;*y=point.y;return true;
}
}
