#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define D2VR_MATCHED_CAPTURE
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include "../src/vr_handedness.h"
#include "../src/vr_settings.h"
#include "../src/txfg_runtime_state.h"
static unsigned checks;
#define CHECK(x) do{++checks;if(!(x)){printf("FAIL %d %s\n",__LINE__,#x);exit(1);}}while(0)
static d2vr_settings::Panel g_vrSettings;
static d2vr_handed::Switch g_handed;
static char g_activeIni[MAX_PATH]{};
static int g_renderW=2000,g_renderH=2000,g_nisMode=2;
static bool g_foveatedSharpen=false;
static int g_dlssMode=0,g_dlssPreset=11;static bool g_dlssJitter=true;
static void SetDlssLiveOptions(bool,bool,bool){}
static float g_foveaSharpness=.2f,g_nisSharpness=.2f;
namespace d2vr_source_quality {enum class Mode{Supersample};}
static auto g_sourceQualityMode=d2vr_source_quality::Mode::Supersample;
static void Log(const char*,...){}
static std::atomic<uint64_t> g_cinemaOverrideRequest{0};
static std::atomic<bool> g_tentacleButtonThrow{false},g_tentacleControllerGuide{false}; static bool g_tentacleTapThrow=false;
static float g_cinemaDistanceM=2.f;static std::atomic<int> g_screenHeightCm{0};
#include "../src/vr_settings_config.inl"
int main(){
    using namespace d2vr_settings;
    char temp[MAX_PATH]{};CHECK(GetTempPathA(MAX_PATH,temp));
    CHECK(GetTempFileNameA(temp,"d2g",0,g_activeIni));
    CHECK(!g_vrSettings.Options().polishText&&!g_vrSettings.Options().polishVoice);
    LoadVrPreferences(g_activeIni);
    CHECK(!g_vrSettings.Options().polishText&&!g_vrSettings.Options().polishVoice);
    CHECK(!g_vrSettings.Options().headRelativeMovement&&!g_vrSettings.Options().weaponLaser);
    for(bool text:{false,true})for(bool voice:{false,true}) {
        CHECK(WritePrivateProfileStringA("VRSettings","PolishText",text?"1":"0",g_activeIni));
        CHECK(WritePrivateProfileStringA("VRSettings","PolishVoice",voice?"1":"0",g_activeIni));
        LoadVrPreferences(g_activeIni);
        CHECK(g_vrSettings.Options().polishText==text&&g_vrSettings.Options().polishVoice==voice);
    }
    for(auto action:{Action::HeadRelativeMovement,Action::WeaponLaser}) {
        ApplyVrSettingsAction(action);CHECK(!g_vrSettings.Options().failed);
    }
    CHECK(GetPrivateProfileIntA("VRSettings","HeadRelativeMovement",0,g_activeIni)==1);
    CHECK(GetPrivateProfileIntA("VRSettings","AimIndicator",0,g_activeIni)==1);
    g_vrSettings.Options()={};LoadVrPreferences(g_activeIni);
    CHECK(g_vrSettings.Options().headRelativeMovement&&g_vrSettings.Options().weaponLaser);
    ApplyVrSettingsAction(Action::HeadRelativeMovement);
    CHECK(!g_vrSettings.Options().headRelativeMovement&&g_vrSettings.Options().weaponLaser);
    ApplyVrSettingsAction(Action::WeaponLaser);
    CHECK(g_vrSettings.Options().weaponLaser==2);
    g_vrSettings.Options()={};LoadVrPreferences(g_activeIni);
    CHECK(g_vrSettings.Options().weaponLaser==2);
    ApplyVrSettingsAction(Action::WeaponLaser);
    g_vrSettings.Options()={};LoadVrPreferences(g_activeIni);
    CHECK(!g_vrSettings.Options().headRelativeMovement&&!g_vrSettings.Options().weaponLaser);
    // Legacy opt-in survives when no new key exists; invalid explicit modes fail closed.
    CHECK(WritePrivateProfileStringA("VRSettings","AimIndicator",nullptr,g_activeIni));
    CHECK(WritePrivateProfileStringA("VRSettings","WeaponLaser","1",g_activeIni));
    LoadVrPreferences(g_activeIni);CHECK(g_vrSettings.Options().weaponLaser==1);
    for(const char* invalid:{"3","-1","4294967295"}) {
        CHECK(WritePrivateProfileStringA("VRSettings","AimIndicator",invalid,g_activeIni));
        LoadVrPreferences(g_activeIni);CHECK(g_vrSettings.Options().weaponLaser==0);
    }
    CHECK(WritePrivateProfileStringA("VRSettings","AimIndicator","0",g_activeIni));
    LoadVrPreferences(g_activeIni);CHECK(g_vrSettings.Options().weaponLaser==0);
    CHECK(GetPrivateProfileIntA("VRSettings","WeaponLaser",0,g_activeIni)==1);
    CHECK(g_vrSettings.Options().cinemaMode==0 && g_vrCinemaMode.load()==0);
    for(unsigned expected:{1u,2u,0u}) {
        g_cinemaOverrideRequest=12345;
        ApplyVrSettingsAction(Action::CinemaMode);CHECK(!g_vrSettings.Options().failed);
        CHECK(g_cinemaOverrideRequest.load()==0);
        CHECK(g_vrSettings.Options().cinemaMode==expected && g_vrCinemaMode.load()==expected);
        CHECK(GetPrivateProfileIntA("VRSettings","CinemaMode",99,g_activeIni)==expected);
        g_vrSettings.Options()={};LoadVrPreferences(g_activeIni);
        CHECK(g_vrSettings.Options().cinemaMode==expected && g_vrCinemaMode.load()==expected);
    }
    for(const char* invalid:{"3","-1","4294967295"}) {
        CHECK(WritePrivateProfileStringA("VRSettings","CinemaMode",invalid,g_activeIni));
        LoadVrPreferences(g_activeIni);CHECK(g_vrSettings.Options().cinemaMode==0 && g_vrCinemaMode.load()==0);
    }
    // Left-handed mode and swapped sticks: off without keys, saved separately,
    // requested at once but active only after the input poll commits.
    using d2vr_handed::HandMap;
    CHECK(!g_vrSettings.Options().leftHanded&&!g_vrSettings.Options().swapSticks);
    CHECK(g_handed.Current()==HandMap{}&&!g_handed.Pending());
    ApplyVrSettingsAction(Action::LeftHanded);CHECK(!g_vrSettings.Options().failed);
    CHECK(g_vrSettings.Options().leftHanded&&!g_vrSettings.Options().swapSticks);
    CHECK(GetPrivateProfileIntA("VRSettings","LeftHanded",99,g_activeIni)==1);
    CHECK(GetPrivateProfileIntA("VRSettings","SwapSticks",99,g_activeIni)==99);
    CHECK(g_handed.Current()==HandMap{}&&g_handed.Requested().Bits()==1);
    ApplyVrSettingsAction(Action::SwapSticks);CHECK(g_handed.Requested().Bits()==3);
    CHECK(GetPrivateProfileIntA("VRSettings","SwapSticks",99,g_activeIni)==1);
    CHECK(g_handed.Commit(true)&&g_handed.Current().Bits()==3);
    ApplyVrSettingsAction(Action::LeftHanded);CHECK(g_handed.Requested().Bits()==2);
    CHECK(GetPrivateProfileIntA("VRSettings","LeftHanded",99,g_activeIni)==0);
    g_vrSettings.Options()={};LoadVrPreferences(g_activeIni); // next start: active directly
    CHECK(!g_vrSettings.Options().leftHanded&&g_vrSettings.Options().swapSticks);
    CHECK(g_handed.Current().Bits()==2&&!g_handed.Pending());
    for(const char* invalid:{"2","-1","4294967295","yes"}) {
        CHECK(WritePrivateProfileStringA("VRSettings","LeftHanded",invalid,g_activeIni));
        CHECK(WritePrivateProfileStringA("VRSettings","SwapSticks",invalid,g_activeIni));
        LoadVrPreferences(g_activeIni);CHECK(g_handed.Current()==HandMap{});
        CHECK(!g_vrSettings.Options().leftHanded&&!g_vrSettings.Options().swapSticks);
    }
    CHECK(g_vrSettings.Options().screenHeight==0&&g_vrSettings.Options().screenDistance==200&&g_cinemaDistanceM==2.f);
    ApplyVrSettingsAction(Action::ScreenHeight);ApplyVrSettingsAction(Action::ScreenHeight);ApplyVrSettingsAction(Action::ScreenDistance);
    CHECK(!g_vrSettings.Options().failed&&g_screenHeightCm.load()==-20&&g_cinemaDistanceM==2.5f);
    g_vrSettings.Options()={};g_screenHeightCm=0;g_cinemaDistanceM=2.f;LoadVrPreferences(g_activeIni);
    CHECK(g_vrSettings.Options().screenHeight==-20&&g_screenHeightCm.load()==-20&&g_cinemaDistanceM==2.5f);
    for(const char* invalid:{"-15","900","text"}) {
        CHECK(WritePrivateProfileStringA("VRSettings","ScreenHeight",invalid,g_activeIni));
        CHECK(WritePrivateProfileStringA("VRSettings","ScreenDistance",invalid,g_activeIni));
        g_cinemaDistanceM=2.f;LoadVrPreferences(g_activeIni);CHECK(g_screenHeightCm.load()==0&&g_cinemaDistanceM==2.f);
    }
    CHECK(!g_tentacleControllerGuide.load()&&!g_tentacleButtonThrow.load());
    CHECK(WritePrivateProfileStringA("Input","TentacleControllerGuide","1",g_activeIni));
    LoadVrPreferences(g_activeIni);
    CHECK(g_vrSettings.Options().tentacleControllerGuide&&g_tentacleControllerGuide.load());
    CHECK(!g_vrSettings.Options().tentacleButtonThrow&&!g_tentacleButtonThrow.load());
    ApplyVrSettingsAction(Action::TentacleButtonThrow);
    CHECK(!g_vrSettings.Options().failed&&g_tentacleButtonThrow.load());
    ApplyVrSettingsAction(Action::TentacleControllerGuide);
    CHECK(!g_vrSettings.Options().failed&&!g_tentacleControllerGuide.load());
    CHECK(GetPrivateProfileIntA("Input","TentacleControllerGuide",99,g_activeIni)==0);
    CHECK(GetPrivateProfileIntA("Input","TentacleButtonThrow",99,g_activeIni)==1);
    CHECK(GetPrivateProfileIntA("VRSettings","TentacleButtonThrow",99,g_activeIni)==99);
    g_vrSettings.Options()={};LoadVrPreferences(g_activeIni);
    CHECK(!g_vrSettings.Options().tentacleControllerGuide&&!g_tentacleControllerGuide.load());
    CHECK(g_vrSettings.Options().tentacleButtonThrow&&g_tentacleButtonThrow.load());

    CHECK(DeleteFileA(g_activeIni));g_activeIni[0]=0;
    ApplyVrSettingsAction(Action::TentacleControllerGuide);
    CHECK(g_vrSettings.Options().failed);
    CHECK(!g_vrSettings.Options().tentacleControllerGuide&&!g_tentacleControllerGuide.load());
    ApplyVrSettingsAction(Action::TentacleButtonThrow);
    CHECK(g_vrSettings.Options().failed);
    CHECK(g_vrSettings.Options().tentacleButtonThrow&&g_tentacleButtonThrow.load());
    g_cinemaOverrideRequest=12345;
    ApplyVrSettingsAction(Action::CinemaMode);CHECK(g_vrSettings.Options().failed);
    CHECK(g_cinemaOverrideRequest.load()==12345);
    CHECK(g_vrSettings.Options().cinemaMode==0 && g_vrCinemaMode.load()==0);
    for(auto action:{Action::LeftHanded,Action::SwapSticks}) { // unsaved = not applied
        ApplyVrSettingsAction(action);CHECK(g_vrSettings.Options().failed);
        CHECK(!g_vrSettings.Options().leftHanded&&!g_vrSettings.Options().swapSticks&&!g_handed.Pending());
    }
    for(auto action:{Action::HeadRelativeMovement,Action::WeaponLaser}) {
        ApplyVrSettingsAction(action);CHECK(g_vrSettings.Options().failed);
        CHECK(!g_vrSettings.Options().headRelativeMovement&&!g_vrSettings.Options().weaponLaser);
    }
    printf("PASS actual gameplay preferences persistence %u checks\n",checks);
}
