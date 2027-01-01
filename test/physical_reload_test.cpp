#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define D2VR_MATCHED_CAPTURE
#include <windows.h>
#include <Xinput.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include "../src/vr_handedness.h"
#include "../src/vr_settings.h"
#include "../src/dual_weapon_wheel.h"
#include "../src/vr_input.h"
#include "../src/psvr2/TriggerPolicy.h"
#include "../assets/weapon-wheel/icons/weapon_icons.h"

static unsigned checks=0;
#define CHECK(v) do{++checks;if(!(v)){std::printf("FAIL line %d %s\n",__LINE__,#v);std::exit(1);}}while(0)
static d2vr_settings::Panel g_vrSettings;
static d2vr_handed::Switch g_handed;
static txvr::reload::Motion g_physicalReload;
static ULONGLONG g_reloadPressUntil=0,g_reloadCueUntil=0,tick=500;
static std::atomic<unsigned> g_reloadMarker{0};
static void StopPhysicalReload(){g_physicalReload.reset();g_reloadPressUntil=g_reloadCueUntil=0;g_reloadMarker.store(0);}
static bool g_inputContext=true,g_haveViews=true,g_weaponWheelEnabled=true,g_in3DGameplayMode=true;
static d2vr_wheel::HoldGate g_wheelGate;
static d2vr_wheel::Equip g_wheelEquip;
static struct {XrViewStateFlags flags=15;} g_trackedFrame;
struct Hand {bool gripValid=true,aimValid=true;float squeeze=0;XrPosef grip{{0,0,0,1},{}},aim{{0,0,0,1},{0,0,-.4f}};};
static Hand g_hands[2];
struct NativeGameplaySample {
    bool mainHandEquipped=true,offHandEquipped=false,alternateHeldTarget=false,nativeTraversal=false;
    unsigned char demonHold=0,firearm[2]{1,0};
    d2vr_input::GrabFeedback grab=d2vr_input::GrabFeedback::Empty;
};
struct WeaponLoadoutSample {
    d2vr_wheel::Loadout loadout{};
    DWORD object[3]{0,88,0},held[2]{88,0};
    int capacity[2]{10,0},handAmmo[2]{0,-1},handReserve[2]{45,-1};
};
static WeaponLoadoutSample inventoryState;
static NativeGameplaySample game;
static bool fresh=true;
static bool CopyNativeGameplay(NativeGameplaySample& out){out=game;return true;}
static bool CopyWeaponLoadout(WeaponLoadoutSample& out,ULONGLONG maxAge){CHECK(maxAge==150);out=inventoryState;return fresh;}
static auto iconState=d2vr_weapon_icons::Icon::Pistol;
static auto IconForSlot(const WeaponLoadoutSample&,int){return iconState;}
static bool MenuConfirmActive(){return false;}
static void Log(const char*,...){}
static XrPosef g_eyePose[2]{};
static XrPosef HeadCenterPose(const XrPosef&,const XrPosef&){return {{0,0,0,1},{}};}
static float ComputeHorizontalYaw(const XrQuaternionf&){return 0;}
static XrVector3f RotVec(const XrQuaternionf&,float x,float y,float z){return {x,y,z};}
#define GetTickCount64() tick
#include "../src/physical_reload.inl"
#undef GetTickCount64

static WORD poll(XrVector3f at,bool focused=true){
    g_hands[0].grip.position=at;tick+=70;XINPUT_GAMEPAD gp{};
    PollPhysicalReload(gp,focused);return gp.wButtons;
}
int main(){
    using namespace txvr::reload;
    const XrVector3f well{0,-.08f,-.40f},lower{0,-.22f,-.4f},away{.33f,0,-.4f};
    for(bool left:{false,true})for(auto mode:{Mode::Manual,Mode::Assisted}){
        StopPhysicalReload();
        g_vrSettings.Options().physicalReload=mode;
        d2vr_handed::HandMap map;map.leftHanded=left;g_handed.Start(map);
        inventoryState={};inventoryState.loadout.hand[0]=1;
        CHECK(!poll(away));
        if(mode==Mode::Manual){
            CHECK(!poll(well) && !poll(well) && !poll(well) && g_reloadMarker==3);
            CHECK(!poll(lower));
        }
        const XrVector3f pouch{left?.22f:-.22f,-.46f,-.16f};
        CHECK(!poll(pouch) && !poll(pouch) && !poll(pouch) && g_reloadMarker==1);
        CHECK(!poll(lower));
        if(mode==Mode::Manual){
            CHECK(!poll(well) && g_reloadMarker==4);
            CHECK(!poll({0,.05f,-.4f}));
            CHECK(poll({0,.05f,-.28f})==XINPUT_GAMEPAD_X);
        } else CHECK(poll(well)==XINPUT_GAMEPAD_X);
        CHECK(poll(well)==XINPUT_GAMEPAD_X && !poll(well));
        CHECK(g_physicalReload.phase()==Phase::Waiting && inventoryState.handAmmo[0]==0);
        inventoryState.handAmmo[0]=10;
        CHECK(!poll(well) && g_physicalReload.phase()==Phase::Neutral);
    }
    for(int gate=0;gate<9;gate++){
        StopPhysicalReload();g_vrSettings.Options().physicalReload=Mode::Assisted;
        inventoryState.handAmmo[0]=0;
        CHECK(!poll(away));
        const XrVector3f pouch{.22f,-.46f,-.16f};
        CHECK(!poll(pouch) && !poll(pouch) && !poll(pouch) && g_reloadMarker==1);
        switch(gate){
        case 0:game.offHandEquipped=true;break;
        case 1:game.nativeTraversal=true;break;
        case 2:fresh=false;break;
        case 3:g_hands[0].squeeze=1;break;
        case 4:g_wheelGate.open=true;break;
        case 5:game.demonHold=1;break;
        case 6:g_hands[0].gripValid=false;break;
        case 7:g_vrSettings.Options().physicalReload=Mode::Off;break;
        }
        CHECK(!poll(well,gate!=8) && !g_reloadMarker && !g_physicalReload.busy());
        game={};fresh=true;g_wheelGate={};g_hands[0]=Hand{};
    }
    std::printf("PASS physical reload input and button pulse %u checks\n",checks);
}
