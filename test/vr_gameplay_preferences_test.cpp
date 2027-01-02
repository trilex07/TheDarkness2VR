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
static bool g_imagePreservingInput=true,g_protectedGestureActions=true,g_protectedLeftAim=true,g_protectedLeftThrow=true;
static bool g_eyeTrackingEnabled=true,g_gazeThrow=true,g_gazeGrab=true,g_throwHeadAim=true;
static float g_cinemaDistanceM=2.f;static std::atomic<int> g_screenHeightCm{0};
#include "../src/gaze_profile_store.h"
static bool tracked=false;
static txeye::Device model=txeye::Device::Quest;
static XrPosef view{{0,0,0,1},{0,0,0}};
static txvr::Calibration::Ray sample{0,0,-1};
static bool ReadCalibrationGaze(txeye::Device& d,txvr::Calibration::Ray& r,XrPosef& head) {
    d=model;r=sample;head=view;return tracked;
}
#include "../src/vr_settings_config.inl"
static void ProfileCases(){
    using namespace d2vr_settings;
    using namespace txvr::profiles;
    auto& o=g_vrSettings.Options();
    CHECK(VrWrite("WristHud",2) && VrWrite("Holsters",2) && VrWrite("ObjectThrow",2));
    CHECK(VrWrite("LeftHanded",1) && VrWrite("DotColor",3));
    CHECK(WritePrivateProfileStringA("VRSettings","HandFitV1","1,0,0,0,0,0,0,0,0,0,75",g_activeIni));
    auto reload=[&](){o={};LoadVrPreferences(g_activeIni);};
    g_eyeTrackingEnabled=false;reload();CHECK(!o.gazeForThrow && o.headFallback);
    g_gazeThrow=false;reload();CHECK(!o.gazeForThrow && !o.headFallback);
    g_gazeThrow=g_eyeTrackingEnabled=true;g_gazeGrab=false;reload();CHECK(o.gazeForThrow && !o.gazeForGrab);
    g_gazeGrab=true;g_protectedLeftThrow=false;reload();CHECK(!o.throwShortcutsConfigured);
    g_protectedLeftThrow=true;reload();CHECK(o.throwShortcutsConfigured);
    for(unsigned percent:{50u,125u,200u,100u}){
        o.requestedScale=percent;ApplyVrSettingsAction(Action::Supersample);
        CHECK(!o.failed && o.pending && o.supersample==percent);
        g_renderW=g_renderH=2000;reload();
        CHECK(g_renderW==int(percent*20) && g_renderH==g_renderW);
    }
    g_vrBaseWidth=3000;o.requestedScale=200;ApplyVrSettingsAction(Action::Supersample);
    CHECK(o.failed && o.supersample==100);reload();CHECK(o.supersample==100);
    const Values original=o;
    CHECK(o.profiles.active==Id::Custom && o.wrist==txvr::wrist::Side::Right);
    auto apply=[&](Action a){ApplyVrSettingsAction(a);CHECK(!o.failed);};
    apply(Action::ProfileHybrid);
    CHECK(o==defaults(Id::Hybrid) && g_wristEnabled.load());
    for(auto a:{Action::WristSide,Action::ReachGrab,Action::FingerCurl,Action::ThrowStyle,Action::HolsterMode,Action::ReloadMode})
        apply(a);
    const Values edited=o;
    CHECK(o.profiles.modified(o));
    apply(Action::ProfileSimulation);
    CHECK(o==defaults(Id::Simulation));
    apply(Action::HolsterMode);
    CHECK(o.holsters==txvr::holsters::Mode::Seated);
    apply(Action::ProfileArcade);
    CHECK(o==defaults(Id::Arcade) && !g_wristEnabled.load());
    reload();CHECK(o.profiles.active==Id::Arcade && o==defaults(Id::Arcade));
    apply(Action::ProfileHybrid);CHECK(o==edited);
    reload();CHECK(o==edited && o.leftHanded && o.dot.color==3 && o.fit.role[0].right==1 && o.fit.support==75);
    CHECK(g_handed.Current().leftHanded);
    char path[MAX_PATH]{};strcpy_s(path,g_activeIni);g_activeIni[0]=0;
    for(auto action:{Action::ProfileArcade,Action::ProfileReset,Action::WristSide,Action::ReloadMode}){
        ApplyVrSettingsAction(action);
        CHECK(o.failed && o==edited && o.profiles.active==Id::Hybrid && g_wristEnabled.load());
    }
    strcpy_s(g_activeIni,path);
    apply(Action::ProfileReset);reload();
    CHECK(o.profiles.active==Id::Hybrid && o==defaults(Id::Hybrid));
    apply(Action::ProfileSimulation);CHECK(o.holsters==txvr::holsters::Mode::Seated);
    apply(Action::ProfileCustom);CHECK(o==original);
    reload();CHECK(o==original && o.profiles.active==Id::Custom);
    CHECK(WritePrivateProfileStringA("VRSettings","HybridV1","111111junk",g_activeIni));
    CHECK(VrWrite("GameplayProfile",2));reload();CHECK(o==defaults(Id::Hybrid));
    CHECK(VrWrite("GameplayProfile",99));reload();CHECK(o==original);
    o={};
}
int main(){
    using namespace d2vr_settings;
    char temp[MAX_PATH]{};CHECK(GetTempPathA(MAX_PATH,temp));
    CHECK(GetTempFileNameA(temp,"d2p",0,g_activeIni));
    ProfileCases();CHECK(DeleteFileA(g_activeIni));
    CHECK(GetTempFileNameA(temp,"d2g",0,g_activeIni));
    CHECK(!g_vrSettings.Options().polishText&&!g_vrSettings.Options().polishVoice);
    LoadVrPreferences(g_activeIni);
    CHECK(!g_vrSettings.Options().polishText&&!g_vrSettings.Options().polishVoice);
    CHECK(!g_vrSettings.Options().headRelativeMovement&&!g_vrSettings.Options().weaponLaser);
    {
        auto& o=g_vrSettings.Options();
        using F=Preferences::Feedback;
        CHECK(!g_wristEnabled.load() && o.wrist==txvr::wrist::Side::Off);
        for(unsigned state:{1u,2u,0u}) {
            ApplyVrSettingsAction(Action::WristSide);
            o={};LoadVrPreferences(g_activeIni);
            CHECK(unsigned(o.wrist)==state && g_wristEnabled.load()==(state!=0));
        }
        CHECK(!o.fingerCurl);
        for(bool state:{true,false}) {
            ApplyVrSettingsAction(Action::FingerCurl);
            o={};LoadVrPreferences(g_activeIni);CHECK(o.fingerCurl==state);
        }
        CHECK(!o.reachGrab);
        for(bool state:{true,false}) {
            ApplyVrSettingsAction(Action::ReachGrab);
            o={};LoadVrPreferences(g_activeIni);CHECK(o.reachGrab==state);
        }
        CHECK(o.throwStyle==txvr::interaction::ThrowMode::Game);
        for(unsigned style:{1u,2u,0u}) {
            ApplyVrSettingsAction(Action::ThrowStyle);
            o={};LoadVrPreferences(g_activeIni);CHECK(unsigned(o.throwStyle)==style);
        }
        CHECK(o.physicalReload==txvr::reload::Mode::Off);
        for(unsigned mode:{1u,2u,0u}) {
            ApplyVrSettingsAction(Action::ReloadMode);
            o={};LoadVrPreferences(g_activeIni);CHECK(unsigned(o.physicalReload)==mode);
        }
        CHECK(o.holsters==txvr::holsters::Mode::Off);
        for(unsigned mode:{1u,2u,0u}) {
            ApplyVrSettingsAction(Action::HolsterMode);
            o={};LoadVrPreferences(g_activeIni);CHECK(unsigned(o.holsters)==mode);
        }
        o.fitRole=1;o.fitRow=3;ApplyVrSettingsAction(Action::FitPlus);
        o.fitRole=0;o.fitRow=2;ApplyVrSettingsAction(Action::FitMinus);
        o.fitRow=5;ApplyVrSettingsAction(Action::FitMinus);
        o={};LoadVrPreferences(g_activeIni);
        CHECK(o.fit.role[0].forward==-1 && o.fit.role[1].pitch==1 && o.fit.support==75);
        CHECK(d2vr_fit::snapshot().role[0].pitch==0);
        o.fitRow=0;
        for(int i=0;i<12;i++)ApplyVrSettingsAction(Action::FitPlus);
        CHECK(o.fit.role[1].right==10);
        ApplyVrSettingsAction(Action::FitReset);
        CHECK(d2vr_fit::snapshot().role[1].pitch==0 && d2vr_fit::snapshot().support==100);
        CHECK(d2vr_fit::parse("1,1,1,1,1,1,1,1,1,1,25x").support==100);
        CHECK(d2vr_fit::parse("1,1,1,1,1,1,1,1,1,1,25").support==25);
        ApplyVrSettingsAction(Action::DotColor);ApplyVrSettingsAction(Action::DotSize);ApplyVrSettingsAction(Action::DotBrightness);
        o={};LoadVrPreferences(g_activeIni);
        CHECK(o.dot.size==2 && o.dot.color==1 && o.dot.brightness==2);
        CHECK(g_vrSettings.Toggle(view,(XrSpace)1));o.page=4;
        ApplyVrSettingsAction(Action::StartCalibration);CHECK(o.page==4 && o.feedback==F::Missing);
        tracked=true;ApplyVrSettingsAction(Action::StartCalibration);CHECK(o.page==5);
        tracked=false;ApplyVrSettingsAction(Action::CapturePoint);CHECK(o.calibration.count==0 && o.feedback==F::Retry);
        tracked=true;model=txeye::Device::Frame;ApplyVrSettingsAction(Action::CapturePoint);
        CHECK(o.page==4 && o.feedback==F::Restart);
        wchar_t old[1024]{},folder[MAX_PATH]{},root[MAX_PATH]{},path[MAX_PATH]{};size_t n=0;
        CHECK(!_wgetenv_s(&n,old,1024,L"LOCALAPPDATA"));
        CHECK(GetTempPathW(MAX_PATH,folder) && GetTempFileNameW(folder,L"txg",0,root));
        CHECK(DeleteFileW(root) && CreateDirectoryW(root,nullptr));
        CHECK(!_wputenv_s(L"LOCALAPPDATA",root));
        swprintf_s(folder,L"%ls\\TrilexVRCore",root);
        swprintf_s(path,L"%ls\\Gaze.QuestPro.txt",folder);
        model=txeye::Device::Quest;ApplyVrSettingsAction(Action::StartCalibration);
        for(unsigned i=0;i<5;++i){
            CHECK(o.calibration.count==i);
            CHECK(TargetRay(g_vrSettings.Surface(),view,i,sample));
            txvr::GazeTrim::fromText("-10","0").apply(sample.x,sample.y,sample.z);
            ApplyVrSettingsAction(Action::CapturePoint);
        }
        CHECK(o.page==4 && o.feedback==F::Saved && !o.failed);
        d2vr_trim::load(g_activeIni);
        CHECK(std::fabs(d2vr_trim::current(model).sx-.0174524f)<1e-5f);
        CHECK(d2vr_trim::current(txeye::Device::Frame).sx==0);
        CHECK(txeye::Correction::load(model).enabled);
        using Share=Preferences::Share;
        tracked=false;
        for(bool left:{false,true})for(bool swap:{false,true}){
            o.leftHanded=left;o.swapSticks=swap;
            ApplyVrSettingsAction(Action::ShareControls);
            CHECK(!o.failed && o.share==Share::Controls);
            auto layout=txvr::controls::offer();
            CHECK(layout && layout->left==left && layout->swap==swap);
        }
        wchar_t controls[MAX_PATH]{};
        swprintf_s(controls,L"%ls\\Controls.txt",folder);
        CHECK(!DarknessControls().pending());
        wchar_t decisions[MAX_PATH]{};
        swprintf_s(decisions,L"%ls\\Controls.ini",folder);
        CHECK(DeleteFileW(decisions));
        CHECK(VrWrite("LeftHanded",0) && VrWrite("SwapSticks",0) && VrWrite("KeepMe",77));
        LoadVrPreferences(g_activeIni);
        CHECK(o.offer && o.offer->left && o.offer->swap);
        o.asking=true;ApplyVrSettingsAction(Action::DeclineControls);
        CHECK(!DarknessControls().pending() && !o.asking && !o.leftHanded && !o.swapSticks);
        ApplyVrSettingsAction(Action::PreviewControls);
        CHECK(o.asking && o.manual);
        HANDLE lock=CreateFileA(g_activeIni,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        CHECK(lock!=INVALID_HANDLE_VALUE);
        ApplyVrSettingsAction(Action::AcceptControls);
        CHECK(o.asking && o.offerFailed && !o.leftHanded && !o.swapSticks);
        CHECK(GetPrivateProfileIntA("VRSettings","LeftHanded",9,g_activeIni)==0);
        CloseHandle(lock);
        ApplyVrSettingsAction(Action::AcceptControls);
        CHECK(!o.asking && !o.offerFailed && o.leftHanded && o.swapSticks);
        CHECK(!g_handed.Commit(false) && !g_handed.Current().Bits());
        CHECK(g_handed.Commit(true) && g_handed.Current().Bits()==3);
        CHECK(GetPrivateProfileIntA("VRSettings","KeepMe",0,g_activeIni)==77);
        CHECK(GetPrivateProfileIntA("VRSettings","SwapSticks",0,g_activeIni)==1);
        CHECK(DeleteFileW(decisions) && DeleteFileW(controls));
        for(auto key:{"LeftHanded","SwapSticks","KeepMe"})
            CHECK(WritePrivateProfileStringA("VRSettings",key,nullptr,g_activeIni));
        ApplyVrSettingsAction(Action::PreviewControls);
        CHECK(!o.asking && o.share==Share::NoControls);
        CHECK(DeleteFileW(path));
        tracked=false;ApplyVrSettingsAction(Action::ShareGaze);CHECK(o.share==Share::Missing);
        tracked=true;model=txeye::Device::Unknown;ApplyVrSettingsAction(Action::ShareGaze);
        CHECK(o.share==Share::Unknown && GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES);
        model=txeye::Device::Quest;ApplyVrSettingsAction(Action::ShareGaze);
        CHECK(!o.failed && o.share==Share::Saved);
        CHECK(txeye::Correction::load(model).enabled && !txeye::Correction::load(txeye::Device::Frame).enabled);
        ApplyVrSettingsAction(Action::ClearSharedGaze);
        CHECK(o.share==Share::Reset && !txeye::Correction::load(model).enabled);
        CHECK(d2vr_trim::current(model).sx>0);
        CHECK(!_wputenv_s(L"LOCALAPPDATA",old));
        wchar_t gameDir[MAX_PATH]{};
        swprintf_s(gameDir,L"%ls\\Darkness2VR",root);
        RemoveDirectoryW(gameDir);
        CHECK(DeleteFileW(path) && RemoveDirectoryW(folder) && RemoveDirectoryW(root));
        ApplyVrSettingsAction(Action::StartCalibration);ApplyVrSettingsAction(Action::CancelCalibration);
        CHECK(o.page==4 && d2vr_trim::current(model).sx>0);
        ApplyVrSettingsAction(Action::ResetCalibration);
        CHECK(o.feedback==F::Reset && d2vr_trim::current(model).sx==0);
        g_vrSettings.Close();o={};LoadVrPreferences(g_activeIni);
    }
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
