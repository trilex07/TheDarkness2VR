// Role map unit tests plus the ACTUAL controller-read block, GestureButtons and
// weapon-wheel opener from the sources, with a fake OpenXR action boundary.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define D2VR_MATCHED_CAPTURE
#include <windows.h>
#include <xinput.h>
#include <openxr/openxr.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include "../src/vr_handedness.h"
#include "../src/vr_input.h"
#include "../src/double_shake_reload.h"
static unsigned checks;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL %d %s\n",__LINE__,#x);std::exit(1);}}while(0)
using namespace d2vr_handed;
template<class T> static T Handle(unsigned v){return (T)uintptr_t(v);}

// ------------------------------------------------ host stubs for actual code
enum Input:unsigned {StickL=1,StickR,TrigL,TrigR,FaceA,FaceB,FaceX,FaceY,Menu,View,ClickL,ClickR};
static XrAction g_actLeftStick=Handle<XrAction>(StickL),g_actRightStick=Handle<XrAction>(StickR),
    g_actLeftTrig=Handle<XrAction>(TrigL),g_actRightTrig=Handle<XrAction>(TrigR),
    g_actA=Handle<XrAction>(FaceA),g_actB=Handle<XrAction>(FaceB),g_actX=Handle<XrAction>(FaceX),g_actY=Handle<XrAction>(FaceY),
    g_actMenu=Handle<XrAction>(Menu),g_actView=Handle<XrAction>(View),g_actStickL=Handle<XrAction>(ClickL),g_actStickR=Handle<XrAction>(ClickR);
static XrPath g_pathHandLeft=100,g_pathHandRight=200;
static struct {float leftX,leftY,rightX,rightY,leftTrigger,rightTrigger;bool down[16];} device;
static unsigned Id(XrAction a){return unsigned(uintptr_t(a));}
// The real bindings exist on one side only; a wrong path must fail the test.
static XrPath Bound(unsigned id){
    return id==StickR||id==TrigR||id==FaceA||id==FaceB||id==ClickR ? g_pathHandRight : g_pathHandLeft;
}
static bool ReadVec2(XrAction a,XrPath p,float* x,float* y){
    CHECK(Id(a)==StickL||Id(a)==StickR);CHECK(p==Bound(Id(a)));
    *x=Id(a)==StickL?device.leftX:device.rightX;*y=Id(a)==StickL?device.leftY:device.rightY;return true;
}
static bool ReadFloat(XrAction a,XrPath p,float* v){
    CHECK(Id(a)==TrigL||Id(a)==TrigR);CHECK(p==Bound(Id(a)));
    *v=Id(a)==TrigL?device.leftTrigger:device.rightTrigger;return true;
}
static bool ReadBool(XrAction a,XrPath p,bool* active=nullptr){
    CHECK(Id(a)>=FaceA && Id(a)<=ClickR);CHECK(p==Bound(Id(a)));if(active)*active=true;return device.down[Id(a)];
}
static SHORT StickShort(float v){return SHORT(v*32767.f);}
static void Log(const char*,...){}
struct TrackedHand {
    XrPosef grip{{0,0,0,1},{}},aim{{0,0,0,1},{}};XrSpaceLocationFlags flags=0;
    bool valid=true,gripValid=true,aimValid=true;float squeeze=0;d2vr_input::Motion motion;
};
static TrackedHand g_hands[2];
static Switch g_handed;
static const char* RoleSideName(int role){return g_handed.Current().Controller(unsigned(role))?"right":"left";}
static float physicalSqueeze[2]{};
static XrVector3f physicalPosition[2]{};
static void LocateTrackedHands(){ // role lookup itself: located_hand_velocity_test
    const auto map=g_handed.Current();
    for(unsigned r=0;r<2;++r){g_hands[r].squeeze=physicalSqueeze[map.Controller(r)];g_hands[r].grip.position=physicalPosition[map.Controller(r)];}
}
static bool g_in3DGameplayMode=true;
static struct {bool open=false;} g_wheelGate;
static bool g_waitForWheelNeutral=false;
static std::atomic<bool> g_nativeMenuPadActive{false};
static bool NativeMenuPresentationActive(){return false;}
static unsigned NativeActionMovies(){return 0;}
static struct {bool Open()const{return false;}} g_vrSettings;
static uint16_t PhysicalAButton(){return XINPUT_GAMEPAD_A;}
static const char* comboKey=nullptr;
static uint16_t ReadPadSetting(const char* key,const char*,uint16_t){comboKey=key;return XINPUT_GAMEPAD_DPAD_UP;}
struct Pad {XINPUT_GAMEPAD gp;bool circle,triangle,menu,view,l3,r3;};
static Pad Read(){
#include "actual_controller_read.inl"
    (void)haveL;(void)haveR;(void)leftActive;(void)rightActive;(void)circleActive;(void)triangleActive;
    return {gp,circleDown,triangleDown,menuDown,viewDown,l3,r3};
}
// ---- GestureButtons
static bool g_gestureBridge=false,g_protectedGestureActions=true,g_tentacleBridge=false,g_haveViews=true;
static struct {bool paused=false;} g_protectedRightTentacle;
struct GestureState {
    d2vr_input::DwellZone objective,reload[2];d2vr_input::DoubleShakeReload doubleShake[2];d2vr_input::Slash slash;
    ULONGLONG objectiveUntil=0,reloadUntil=0,slashUntil=0;
    ULONGLONG reloadUntilByHand[2]{},doubleShakeUntilByHand[2]{};bool grabbed=false;
};
static GestureState g_gestures;
static struct {XrFrameState state{XR_TYPE_FRAME_STATE};XrViewStateFlags flags=~XrViewStateFlags(0);} g_trackedFrame;
static XrPosef g_eyePose[2]={{{0,0,0,1},{0,1.6f,0}},{{0,0,0,1},{0,1.6f,0}}};
static XrPosef HeadCenterPose(const XrPosef& a,const XrPosef&){return a;}
static bool NativeJackieInputAllowed(){return true;}
static XrVector3f RotVec(const XrQuaternionf&,float x,float y,float z){return {x,y,z};} // identity head
static float ComputeHorizontalYaw(const XrQuaternionf&){return 0;}
static bool DoubleShakeReloadGesture(int,bool,const XINPUT_GAMEPAD&,double){return false;}
#include "actual_gesture_buttons.inl"

static HandMap Map(bool left,bool sticks){HandMap m;m.leftHanded=left;m.swapSticks=sticks;return m;}
static WORD Dwell(unsigned controller,XrVector3f at){
    g_gestures={};
    for(auto& p:physicalPosition)p={0,0,-.6f};
    WORD result=0;const XINPUT_GAMEPAD idle{};
    for(unsigned i=0;i<60;++i){
        if(i==10)physicalPosition[controller]=at; // leave, then enter the zone
        g_trackedFrame.state.predictedDisplayTime+=11000000;LocateTrackedHands();
        for(auto& h:g_hands)h.motion={};
        result|=GestureButtons(idle);
    }
    return result;
}
int main(){
    // --- pure map
    const HandMap off;
    CHECK(off.Controller(WeaponHand)==RightController && off.Controller(OffHand)==LeftController);
    CHECK(off.MoveStick()==LeftController && off.TurnStick()==RightController);
    CHECK(off.FaceAB()==RightController && off.FaceXY()==LeftController && off.Side(WeaponHand)==1.f && off.Side(OffHand)==-1.f);
    for(unsigned bits=0;bits<4;++bits){
        const auto m=HandMap::FromBits(bits);CHECK(m.Bits()==bits);
        CHECK(m.leftHanded==((bits&1)!=0) && m.swapSticks==((bits&2)!=0));
        CHECK(m.Controller(0)!=m.Controller(1) && m.MoveStick()!=m.TurnStick());
        for(unsigned r=0;r<2;++r){CHECK(m.Role(m.Controller(r))==r);CHECK(m.Side(r)==(m.Controller(r)?1.f:-1.f));}
        CHECK(m.Controller(WeaponHand)==(m.leftHanded?LeftController:RightController));
        CHECK(m.TurnStick()==(m.swapSticks?LeftController:RightController)); // independent switches
        // The weapon wheel opens at the hand on the turning stick, whatever its role.
        CHECK(m.Role(m.TurnStick())==(m.leftHanded==m.swapSticks?WeaponHand:OffHand));
        // Menu paging keeps physical sides whichever role the grips play.
        for(unsigned grips=0;grips<4;++grips){
            const bool physicalL=(grips&1)!=0,physicalR=(grips&2)!=0;
            const WORD roles=WORD(((m.Controller(OffHand)?physicalR:physicalL)?XINPUT_GAMEPAD_LEFT_SHOULDER:0)|
                ((m.Controller(WeaponHand)?physicalR:physicalL)?XINPUT_GAMEPAD_RIGHT_SHOULDER:0)|XINPUT_GAMEPAD_A);
            CHECK(MenuShoulders(m,roles,WORD(XINPUT_GAMEPAD_LEFT_SHOULDER),WORD(XINPUT_GAMEPAD_RIGHT_SHOULDER))==
                WORD((physicalL?XINPUT_GAMEPAD_LEFT_SHOULDER:0)|(physicalR?XINPUT_GAMEPAD_RIGHT_SHOULDER:0)));
        }
    }
    // --- live switch
    {
        Switch s;CHECK(!s.Pending() && !s.Commit(true) && s.Current()==off);
        s.Request(Map(true,false));CHECK(s.Pending() && s.Current()==off);
        CHECK(!s.Commit(false) && s.Current()==off);               // held input: old map stays
        CHECK(s.Commit(true) && s.Current()==Map(true,false));CHECK(!s.Commit(true)); // exactly once
        s.Request(Map(true,true));s.Request(Map(true,false));CHECK(!s.Commit(true));  // toggled back while held
        s.Start(Map(false,true));CHECK(!s.Pending() && s.Current()==Map(false,true));
    }
    // --- actual controller-read block: every physical input, all four maps
    for(unsigned bits=0;bits<4;++bits){
        const auto m=HandMap::FromBits(bits);g_handed.Start(m);
        device={};device.leftX=.25f;device.leftY=.5f;device.rightX=-.75f;device.rightY=-.125f;device.leftTrigger=.2f;device.rightTrigger=.8f;
        auto p=Read();
        CHECK(p.gp.sThumbLX==StickShort(m.swapSticks?-.75f:.25f) && p.gp.sThumbLY==StickShort(m.swapSticks?-.125f:.5f));
        CHECK(p.gp.sThumbRX==StickShort(m.swapSticks?.25f:-.75f) && p.gp.sThumbRY==StickShort(m.swapSticks?.5f:-.125f));
        CHECK(p.gp.bLeftTrigger==BYTE((m.leftHanded?.8f:.2f)*255) && p.gp.bRightTrigger==BYTE((m.leftHanded?.2f:.8f)*255));
        CHECK(!p.gp.wButtons && !p.circle && !p.triangle && !p.menu && !p.view && !p.l3 && !p.r3);
        for(unsigned id=FaceA;id<=ClickR;++id){
            device={};device.down[id]=true;p=Read();
            const unsigned role=!m.leftHanded?id:id==FaceA?FaceX:id==FaceX?FaceA:id==FaceB?FaceY:id==FaceY?FaceB:id;
            CHECK(((p.gp.wButtons&XINPUT_GAMEPAD_A)!=0)==(role==FaceA));
            CHECK(((p.gp.wButtons&XINPUT_GAMEPAD_B)!=0)==(role==FaceB) && p.circle==(role==FaceB));
            CHECK(((p.gp.wButtons&XINPUT_GAMEPAD_X)!=0)==(role==FaceX) && p.triangle==(role==FaceY));
            CHECK(p.menu==(id==Menu) && p.view==(id==View)); // system buttons never move
            CHECK(p.l3==(id==(m.swapSticks?ClickR:ClickL)) && p.r3==(id==(m.swapSticks?ClickL:ClickR)));
        }
        // Chords: off-hand grip + turning stick, weapon-hand grip + face button.
        device={};(m.TurnStick()?device.rightX:device.leftX)=1;
        physicalSqueeze[m.Controller(OffHand)]=1;p=Read();
        CHECK(p.gp.wButtons==XINPUT_GAMEPAD_DPAD_RIGHT && !p.gp.sThumbRX);
        g_wheelGate.open=true;p=Read();
        CHECK(!p.gp.wButtons && p.gp.sThumbRX==StickShort(1));
        g_wheelGate.open=false;g_waitForWheelNeutral=true;p=Read();
        CHECK(!p.gp.wButtons && p.gp.sThumbRX==StickShort(1));
        g_waitForWheelNeutral=false;
        physicalSqueeze[0]=physicalSqueeze[1]=0;physicalSqueeze[m.Controller(WeaponHand)]=1;
        device={};device.down[m.leftHanded?FaceY:FaceB]=true;comboKey=nullptr;p=Read();
        CHECK(p.gp.wButtons==XINPUT_GAMEPAD_DPAD_UP && !p.circle && comboKey && !strcmp(comboKey,"ComboR1Circle"));
        physicalSqueeze[0]=physicalSqueeze[1]=0;device={};
    }
    // --- actual gesture zones: body sides follow the controller, jobs the role
    for(unsigned bits=0;bits<4;++bits){
        const auto m=HandMap::FromBits(bits);g_handed.Start(m);
        const float offSide=m.leftHanded?1.f:-1.f;
        const unsigned offController=m.Controller(OffHand),weaponController=m.Controller(WeaponHand);
        const XrVector3f temple{.18f*offSide,1.58f,-.08f};
        CHECK(Dwell(offController,temple)&XINPUT_GAMEPAD_BACK);
        CHECK(!(Dwell(weaponController,temple)&XINPUT_GAMEPAD_BACK));
        CHECK(!(Dwell(offController,{-.18f*offSide,1.58f,-.08f})&XINPUT_GAMEPAD_BACK));
        // Each controller still reloads at its own hip.
        for(unsigned c=0;c<2;++c){
            const float hip=c?.23f:-.23f;
            CHECK(Dwell(c,{hip,.55f,0})&XINPUT_GAMEPAD_X);
            CHECK(!(Dwell(c,{-hip,.55f,0})&XINPUT_GAMEPAD_X));
        }
    }
    CHECK(!strcmp(RoleSideName(1),"left") && !strcmp(RoleSideName(0),"right"));
    std::printf("PASS handedness map, live switch, actual controller read and gesture sides %u checks\n",checks);
}
