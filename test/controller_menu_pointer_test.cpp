#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#include "../src/controller_menu_pointer.h"
#include "../src/vr_settings.h"
#include "../src/native_flash_cursor.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
static unsigned checks;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL %d %s\n",__LINE__,#x);std::exit(1);}}while(0)
static bool ready=false,nativeMenu=true,g_in3DGameplayMode=false,g_inputContext=false;
static LONG g_nativeRegionManager=0;
namespace d2vr_action_movies {enum Bits:unsigned {Pause=1,Title=2};}
static unsigned menuFlags=0;static unsigned NativeVrMenuFlags(){return menuFlags;}
static unsigned NativeActionMovies(){return 0;}
static bool ControllerMenuConfirmReady(){return ready;}
static bool MenuConfirmActive(){return nativeMenu;}
using d2vr_flash_cursor::Target;static Target route=Target::Pad;static bool clickHeld=false;static unsigned clickPresses=0;
static Target MenuLaserTarget(){return route;}
static void RequestMenuLaserClick(bool begin){clickPresses+=begin;clickHeld=true;}
static void ReleaseMenuLaserClick(){clickHeld=false;}
static void Log(const char*,...){}
#include "d2vr_menu_confirm_under_test.inl"
static XINPUT_GAMEPAD Confirm(BYTE trigger,WORD buttons=0){
    XINPUT_GAMEPAD gp{};gp.bRightTrigger=trigger;gp.wButtons=buttons;
    ApplyMenuTriggerConfirm(gp);return gp;
}
static bool FirstItemTest() {
    using d2vr_flash_cursor::FirstItem;
    FirstItem a; // title, then the menu: two 120 ms steps after 800 ms, never again
    bool ok=!a.Update(1000,false,true,false) && !a.Update(2000,true,false,false) && !a.Update(2799,true,false,false) &&
        a.Update(2800,true,false,false) && a.Update(2919,true,false,false) && !a.Update(2920,true,false,false) && !a.Update(3119,true,false,false) &&
        a.Update(3120,true,false,false) && a.Update(3239,true,false,false) && !a.Update(3240,true,false,false) &&
        !a.Update(9000,false,false,false) && !a.Update(10000,true,false,false) && !a.Update(12000,true,false,false);
    FirstItem b; // the player was first
    ok=ok && !b.Update(1000,true,false,false) && !b.Update(1500,true,true,false) && !b.Update(9000,true,false,false);
    for(int k=0;k<3;++k) { // navigation, laser or a closed menu between the steps drops the second one
        FirstItem d;
        ok=ok && !d.Update(1000,true,false,false) && d.Update(1800,true,false,false) &&
            !d.Update(2000,k!=2,k==0,k==1) && !d.Update(2150,true,false,false) && !d.Update(9000,true,false,false);
    }
    FirstItem c; // the laser owns the selection until it leaves
    return ok && !c.Update(1000,true,false,true) && !c.Update(5000,true,false,true) && !c.Update(5500,true,false,false) && c.Update(5800,true,false,false);
}
int main(){
    CHECK(FirstItemTest());
    using namespace d2vr_menu;
    Surface s{1,12,(XrSpace)1,{{0,0,0,1},{0,0,-2}},4,2,{0,0,2000,1000}};
    XrPosef aim{{0,0,0,1},{.2f,0,0}};Hit hit;
    CHECK(ControllerHit(s,aim,true,s.space,hit));CHECK(hit.x==1100&&hit.y==500);
    CHECK(CursorReady(hit,1100,500,.01));CHECK(!CursorReady(hit,1000,500,.01));
    CHECK(!CursorReady(hit,1100,500,.151));CHECK(!CursorReady(hit,1100,500,-.001));
    CHECK(!ControllerHit(s,aim,false,s.space,hit));CHECK(!ControllerHit(s,aim,true,(XrSpace)2,hit));
    auto outside=aim;outside.position.x=3;CHECK(!ControllerHit(s,outside,true,s.space,hit));
    auto behind=aim;behind.position.z=-3;CHECK(!ControllerHit(s,behind,true,s.space,hit));
    auto bad=s;bad.frame=0;CHECK(!ControllerHit(bad,aim,true,s.space,hit));
    bad=s;bad.width=0;CHECK(!ControllerHit(bad,aim,true,s.space,hit));
    // Main-menu quad and enlarged pause-menu projection use their own extents.
    for(float width:{1.f,2.f,4.f})for(float height:{1.f,2.f,3.f}){
        s.width=width;s.height=height;
        for(int i=-4;i<=4;++i){
            aim.position={width*i*.1f,height*i*.05f,0};
            CHECK(ControllerHit(s,aim,true,s.space,hit));
            CHECK(std::abs(hit.u-(.5+i*.1))<1e-6);CHECK(std::abs(hit.v-(.5-i*.05))<1e-6);
            Aim ray;ray.frame=s.frame;ray.space=s.space;ray.tracked=ray.menu=true;ray.pose=aim;
            XrPosef beam{};XrExtent2Df size{};
            if(i)CHECK(d2vr_settings::Laser(s,ray,{{0,0,0,1},{0,0,0}},beam,size));
        }
    }
    Confirm(0);auto gp=Confirm(255);CHECK(!(gp.wButtons&XINPUT_GAMEPAD_A));CHECK(!gp.bRightTrigger);
    ready=true;gp=Confirm(255);CHECK(gp.wButtons&XINPUT_GAMEPAD_A);CHECK(!gp.bRightTrigger);
    ready=false;gp=Confirm(255);CHECK(gp.wButtons&XINPUT_GAMEPAD_A); // one continuous native hold
    gp=Confirm(0);CHECK(!(gp.wButtons&XINPUT_GAMEPAD_A));
    gp=Confirm(255);CHECK(!(gp.wButtons&XINPUT_GAMEPAD_A));
    Confirm(0);nativeMenu=false;gp=Confirm(255);CHECK(gp.bRightTrigger==255);CHECK(!(gp.wButtons&XINPUT_GAMEPAD_A));
    Confirm(0);nativeMenu=true;ready=true;gp=Confirm(255,XINPUT_GAMEPAD_B);CHECK(gp.wButtons&XINPUT_GAMEPAD_A);CHECK(gp.wButtons&XINPUT_GAMEPAD_B);
    gp=Confirm(0,XINPUT_GAMEPAD_A);CHECK(gp.wButtons&XINPUT_GAMEPAD_A); // physical A untouched
    // Laser route: a pull is one mouse click and never the pad A that would
    // confirm the focused OK of a question while the laser is on Cancel.
    Confirm(0);route=Target::Click;ready=true;gp=Confirm(255);
    CHECK(!(gp.wButtons&XINPUT_GAMEPAD_A));CHECK(!gp.bRightTrigger);CHECK(clickHeld&&clickPresses==1);
    ready=false;gp=Confirm(255);CHECK(clickHeld&&clickPresses==1);CHECK(!(gp.wButtons&XINPUT_GAMEPAD_A));
    route=Target::Pad;gp=Confirm(255);CHECK(!(gp.wButtons&XINPUT_GAMEPAD_A)); // no switch to A inside one pull
    gp=Confirm(0);CHECK(!clickHeld);CHECK(!(gp.wButtons&XINPUT_GAMEPAD_A));
    route=Target::Click;ready=false;gp=Confirm(255);CHECK(!clickHeld&&clickPresses==1); // off the menu: nothing
    ready=true;gp=Confirm(255);CHECK(clickHeld&&clickPresses==2);
    g_nativeRegionManager=5;gp=Confirm(255);CHECK(!clickHeld);CHECK(!(gp.wButtons&XINPUT_GAMEPAD_A)); // menu gone
    Confirm(0);route=Target::Pad;gp=Confirm(255);CHECK(gp.wButtons&XINPUT_GAMEPAD_A);Confirm(0); // pad navigation
    // "Press Enter": pad A on any pull, wherever the laser points, one hold.
    menuFlags=d2vr_action_movies::Title;ready=false;route=Target::Click;gp=Confirm(255);
    CHECK(gp.wButtons==XINPUT_GAMEPAD_A);CHECK(!gp.bRightTrigger);CHECK(!clickHeld&&clickPresses==2);
    menuFlags=0;ready=true;gp=Confirm(255);CHECK(gp.wButtons==XINPUT_GAMEPAD_A);CHECK(clickPresses==2); // main menu opened
    gp=Confirm(0);CHECK(!gp.wButtons);ready=false;gp=Confirm(255);CHECK(!gp.wButtons);Confirm(0);ready=true;
    // Question window: the answer is the hint under the laser, fixed for the pull.
    route=Target::Decline;gp=Confirm(255);CHECK(gp.wButtons==XINPUT_GAMEPAD_B);CHECK(!gp.bRightTrigger);
    route=Target::Accept;gp=Confirm(255);CHECK(gp.wButtons==XINPUT_GAMEPAD_B);Confirm(0);
    gp=Confirm(255);CHECK(gp.wButtons==XINPUT_GAMEPAD_A);Confirm(0);
    route=Target::Nothing;gp=Confirm(255);CHECK(!gp.wButtons&&!gp.bRightTrigger);
    route=Target::Accept;gp=Confirm(255);CHECK(!gp.wButtons);Confirm(0); // a pull beside the hints cannot slide onto OK
    CHECK(!clickHeld&&clickPresses==2);
    std::printf("PASS controller menu projection/readiness/actual confirm %u checks\n",checks);
}
