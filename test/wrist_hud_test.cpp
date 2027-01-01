#define NOMINMAX
#include <windows.h>
#include <vector>
#include <cstdio>
#include "../src/vr_handedness.h"
#include "../src/vr_settings.h"
#include "../src/dual_weapon_wheel.h"
#include "../src/weapon_wheel_raster.h"
#include "../src/ammo_hud.h"
#include "actual_wrist_pose.inl"
static int checks=0;
#define CHECK(v) do{++checks;if(!(v)){printf("FAIL line %d %s\n",__LINE__,#v);exit(1);}}while(0)
static d2vr_settings::Panel g_vrSettings;
static d2vr_handed::Switch g_handed;
static bool g_inputContext=true,g_haveViews=true,g_in3DGameplayMode=true,g_weaponWheelEnabled=true,g_ammoHudEnabled=true;
static d2vr_wheel::HoldGate g_wheelGate;
static std::atomic<unsigned> g_reloadMarker{0};
static XrSpace g_xrSpace=(XrSpace)1,g_handGripSpace[2]={(XrSpace)2,(XrSpace)3};
static XrSessionState g_xrSessionState=XR_SESSION_STATE_FOCUSED;
static bool XrContext11(){return true;}
static struct {XrViewStateFlags flags=15;uint64_t id=1;} g_trackedFrame;
static struct {bool gripValid=false;uint64_t gripFrame=1;XrPosef grip{};} g_hands[2];
static XrPosef g_eyePose[2]={{{0,0,0,1},{}},{{0,0,0,1},{}}};
static bool cinema=false,menu=false,fresh=true;
static bool NativeJackieInputAllowed(){return true;}
static bool NativeActionMovies(){return false;}
static bool CinemaSceneThisFrame(){return cinema;}
static bool MenuConfirmActiveThisFrame(){return menu;}
struct NativeGameplaySample {DWORD inventory=17;bool mainHandEquipped=true,offHandEquipped=true;int wristHealth=85;};
static NativeGameplaySample ownerData;
static bool CopyNativeGameplay(NativeGameplaySample& out){out=ownerData;return fresh;}
struct WeaponLoadoutSample {
    DWORD inventoryOwner=17,held[2]{44,55},object[3]{0,44,55};
    int handAmmo[2]{12,4},handReserve[2]{60,10},capacity[2]{12,16},maxAmmo[3]{0,12,16};
    struct {int hand[2]{1,2};} loadout;
};
static WeaponLoadoutSample guns;
static bool CopyWeaponLoadout(WeaponLoadoutSample& s,ULONGLONG age=1000){CHECK(age==150 || age==1000);s=guns;return true;}
struct QuadAtlas {
    int cell,width;bool ready=true,publish=true;
    unsigned revision=0,maxLayers=8;
    std::vector<uint32_t> pixels,scratch;
    QuadAtlas(const char*,int c,int n):cell(c),width(c*n),pixels(width*c),scratch(d2vr_wheel_raster::ScratchPixels(c)){}
    void Reset(){std::fill(pixels.begin(),pixels.end(),0);}
    bool Ensure(){return ready;}
    bool Publish(){return publish;}
    d2vr_wheel_raster::Target Cell(int i){return {pixels.data(),width,cell,width,i*cell,0,cell};}
    void Quad(XrCompositionLayerQuad& q,int,XrSpace space,XrPosef pose,float w){q.space=space;q.pose=pose;q.size={w,w};}
};
static QuadAtlas g_ammoAtlas("ammo",128,2),g_wheelAtlas("wheel",1,1);
static int g_ammoDrawn[2]{-3,-3},g_ammoReserveDrawn[2]{-3,-3};
static ULONGLONG tick=100;
#define GetTickCount64() tick
#include "../src/wrist_hud.inl"
#undef GetTickCount64
static void AppendWheelQuads(const XrCompositionLayerBaseHeader**,uint32_t&,uint32_t,XrCompositionLayerQuad*){}
static void AppendGazeDot(const XrCompositionLayerBaseHeader**,uint32_t&,uint32_t,XrCompositionLayerQuad&){}
static void AppendReloadCue(const XrCompositionLayerBaseHeader**,uint32_t&,uint32_t,XrCompositionLayerQuad&){}
#include "actual_wrist_layers.inl"
int main(){
    using txvr::wrist::Side;
    for(bool leftHanded:{false,true})for(unsigned side:{0u,1u}){
        ResetWristHud();g_handed.Start({leftHanded,false});
        unsigned role=g_handed.Current().Role(side);
        g_hands[1-role].gripValid=false;
        auto& hand=g_hands[role];hand.gripValid=true;
        hand.grip={{0,side?-.70710678f:.70710678f,0,.70710678f},{0,0,-.45f}};
        auto& option=g_vrSettings.Options().wrist;option=Side::Off;
        const XrCompositionLayerBaseHeader* layers[8]{};
        XrCompositionLayerQuad q[7]{};
        auto draw=[&](unsigned dt,int ammo,unsigned limit=8){
            tick+=dt;uint32_t count=1;
            const auto num=AppendWeaponWheelLayers(layers,count,limit,q,true);
            CHECK(count<=limit && num==unsigned(ammo));
            return count>num+1;
        };
        CHECK(!draw(10,2));option=side?Side::Right:Side::Left;
        CHECK(!draw(10,2));CHECK(!draw(110,2));CHECK(draw(10,1));
        CHECK(q[6].space==g_xrSpace && q[6].size.width==.115f);
        CHECK(q[6].pose.position.x*(side?-1:1)>.08f);
        CHECK(layers[2]==reinterpret_cast<const XrCompositionLayerBaseHeader*>(&q[2+1-role]));
        CHECK(g_wristDrawn.health==85 && g_wristDrawn.gun[1].rounds==4);
        const auto rev=g_wristAtlas.revision;
        CHECK(draw(10,1) && rev==g_wristAtlas.revision);
        guns.handAmmo[1]=3;CHECK(draw(10,1) && g_wristAtlas.revision==rev+1);guns.handAmmo[1]=4;
        CHECK(!draw(10,0,1));
        g_wristAtlas.publish=false;CHECK(!draw(10,2));g_wristAtlas.publish=true;
        guns.inventoryOwner=99;CHECK(draw(10,2) && !g_wristDrawn.gun[0].valid());
        ownerData.wristHealth=-1;CHECK(!draw(10,2));ownerData.wristHealth=85;guns.inventoryOwner=17;
        g_ammoHudEnabled=false;CHECK(draw(10,0));g_ammoHudEnabled=true;
        for(int i=0;i<8;i++){
            CHECK(draw(120,1));
            if(i==0)menu=true;
            if(i==1)hand.gripValid=false;
            if(i==2)hand.gripFrame=0;
            if(i==3)cinema=true;
            if(i==4)fresh=false;
            if(i==5)g_reloadMarker=1;
            if(i==6)g_trackedFrame.flags=0;
            if(i==7)g_wheelGate.down=true;
            CHECK(!draw(10,2));
            menu=cinema=g_wheelGate.down=false;hand.gripValid=fresh=true;hand.gripFrame=1;
            g_reloadMarker=0;g_trackedFrame.flags=15;CHECK(!draw(10,2));
        }
    }
    printf("PASS wrist visibility, physical sides, data freshness and layer fallback: %d checks\n",checks);
}
