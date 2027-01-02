#include <atomic>
#include "gaze_share.h"
static txvr::controls::LocalProfile DarknessControls(){
    txvr::controls::LocalProfile profile;
    profile.init(L"The Darkness II");
    return profile;
}
static std::atomic<unsigned> g_vrCinemaMode{0};
static std::atomic<bool> g_wristEnabled{false};
// Settings persist to the same absolute INI selected by LoadConfig. Resource
// dimensions are startup-only; no resize is attempted from controller polling.
static int g_vrBaseWidth=0,g_vrBaseHeight=0,g_vrNisMode=2;
static HANDLE g_vrLanguageHelper=nullptr;
static bool VrWrite(const char* key,unsigned value,const char* section="VRSettings") {
    char text[32];sprintf_s(text,"%u",value);
    return g_activeIni[0] && WritePrivateProfileStringA(section,key,text,g_activeIni)!=FALSE;
}
static constexpr const char* kProfileKeys[]={nullptr,"ArcadeV1","HybridV1","SimulationV1"};
static void LoadVrPreferences(const char* ini) {
    auto& o=g_vrSettings.Options();
    g_vrBaseWidth=g_renderW;g_vrBaseHeight=g_renderH;
    g_vrNisMode=g_nisMode==3?3:2;
    o.nis=GetPrivateProfileIntA("VRSettings","NIS",g_nisMode!=0,ini)!=0;
    o.nisPercent=std::clamp(GetPrivateProfileIntA("VRSettings","NISPercent",
        unsigned((g_foveatedSharpen?g_foveaSharpness:g_nisSharpness)*100+.5f),ini),0u,100u);
    o.supersample=GetPrivateProfileIntA("VRSettings","Supersampling",100,ini);
    if(o.supersample<50 || o.supersample>200 || o.supersample%5)o.supersample=100;
    o.headRelativeMovement=GetPrivateProfileIntA("VRSettings","HeadRelativeMovement",0,ini)!=0;
    o.tentacleControllerGuide=GetPrivateProfileIntA("Input","TentacleControllerGuide",0,ini)!=0;
    o.tentacleButtonThrow=GetPrivateProfileIntA("Input","TentacleButtonThrow",0,ini)!=0;
    g_tentacleControllerGuide=o.tentacleControllerGuide;
    g_tentacleButtonThrow=o.tentacleButtonThrow;
    o.tentacleTapThrow=g_tentacleTapThrow;
#ifdef D2VR_MATCHED_CAPTURE
    o.throwShortcutsConfigured=g_imagePreservingInput && g_protectedGestureActions &&
        g_protectedLeftAim && g_protectedLeftThrow;
#else
    o.throwShortcutsConfigured=false;
#endif
    o.gazeForThrow=g_eyeTrackingEnabled && g_gazeThrow;
    o.gazeForGrab=g_gazeGrab;
    o.headFallback=g_gazeThrow && g_throwHeadAim;
    o.screenHeight=int(GetPrivateProfileIntA("VRSettings","ScreenHeight",0,ini));
    if(!d2vr_settings::ScreenHeightValid(o.screenHeight))o.screenHeight=0;
    // No key: [Render] DistanceM stays in charge.
    o.screenDistance=GetPrivateProfileIntA("VRSettings","ScreenDistance",0,ini);
    if(d2vr_settings::ScreenDistanceValid(o.screenDistance))g_cinemaDistanceM=o.screenDistance*.01f;
    else o.screenDistance=unsigned(g_cinemaDistanceM*100+.5f);
    g_screenHeightCm.store(o.screenHeight,std::memory_order_relaxed);
    o.leftHanded=GetPrivateProfileIntA("VRSettings","LeftHanded",0,ini)==1;
    o.swapSticks=GetPrivateProfileIntA("VRSettings","SwapSticks",0,ini)==1;
    {d2vr_handed::HandMap map;map.leftHanded=o.leftHanded;map.swapSticks=o.swapSticks;g_handed.Start(map);}
    o.offer=txvr::controls::pendingChange(DarknessControls(),{o.leftHanded,o.swapSticks});
    const unsigned legacyLaser=GetPrivateProfileIntA("VRSettings","WeaponLaser",0,ini)!=0;
    o.weaponLaser=GetPrivateProfileIntA("VRSettings","AimIndicator",legacyLaser,ini);
    if(o.weaponLaser>2)o.weaponLaser=0;
    const unsigned wrist=GetPrivateProfileIntA("VRSettings","WristHud",0,ini);
    o.wrist=txvr::wrist::Side(wrist<3?wrist:0);
    o.fingerCurl=GetPrivateProfileIntA("VRSettings","FingerCurl",0,ini)==1;
    o.reachGrab=GetPrivateProfileIntA("VRSettings","ReachGrab",0,ini)==1;
    const unsigned style=GetPrivateProfileIntA("VRSettings","ObjectThrow",0,ini);
    o.throwStyle=txvr::interaction::ThrowMode(style<3?style:0);
    const unsigned reloadMode=GetPrivateProfileIntA("VRSettings","PhysicalReload",0,ini);
    o.physicalReload=txvr::reload::Mode(reloadMode<3?reloadMode:0);
    const unsigned layout=GetPrivateProfileIntA("VRSettings","Holsters",0,ini);
    o.holsters=txvr::holsters::Mode(layout<3?layout:0);
    o.profiles={};
    for(unsigned i=1;i<4;++i) {
        char text[16]{};
        GetPrivateProfileStringA("VRSettings",kProfileKeys[i],"",text,sizeof text,ini);
        txvr::profiles::decode(text,o.profiles.slots[i]);
    }
    const unsigned selected=GetPrivateProfileIntA("VRSettings","GameplayProfile",0,ini);
    o.profiles.select(txvr::profiles::Id(selected<4?selected:0),o);
    g_wristEnabled.store(o.wrist!=txvr::wrist::Side::Off);
    char fitLine[128]{};
    GetPrivateProfileStringA("VRSettings","HandFitV1","",fitLine,sizeof fitLine,ini);
    o.fit=d2vr_fit::parse(fitLine);
    d2vr_fit::publish(o.fit);
    o.dot.size=GetPrivateProfileIntA("VRSettings","DotSize",1,ini);
    o.dot.brightness=GetPrivateProfileIntA("VRSettings","DotBrightness",1,ini);
    o.dot.color=GetPrivateProfileIntA("VRSettings","DotColor",0,ini);
    if(o.dot.size>3)o.dot.size=1;
    if(o.dot.brightness>2)o.dot.brightness=1;
    if(o.dot.color>3)o.dot.color=0;
    o.cinemaMode=GetPrivateProfileIntA("VRSettings","CinemaMode",0,ini);
    if(o.cinemaMode>2)o.cinemaMode=0;
    g_vrCinemaMode.store(o.cinemaMode,std::memory_order_release);
    o.polishVoice=GetPrivateProfileIntA("VRSettings","PolishVoice",0,ini)!=0;
    o.polishText=GetPrivateProfileIntA("VRSettings","PolishText",0,ini)!=0;
    o.dlssEnabled=(g_dlssMode>0);
    o.dlssHighPreset=(g_dlssPreset!=6 && g_dlssPreset!=5);
    o.dlssJitter=g_dlssJitter;
    d2vr_txfg::LoadDefaultIni();
#ifdef D2VR_MATCHED_CAPTURE
    const unsigned width=unsigned(g_vrBaseWidth)*o.supersample/100;
    const unsigned height=unsigned(g_vrBaseHeight)*o.supersample/100;
    if(o.supersample!=100 && d2vr_settings::SupersampleFits(g_vrBaseWidth,g_vrBaseHeight,o.supersample)) {
        g_renderW=int(width);g_renderH=int(height);g_sourceQualityMode=d2vr_source_quality::Mode::Supersample;
    } else if(o.supersample!=100){o.supersample=100;o.failed=true;}
#else
    o.supersample=100;
#endif
    g_nisMode=o.nis?g_vrNisMode:0;
    g_nisSharpness=g_foveaSharpness=o.nisPercent*.01f;
    o.pending=(GetPrivateProfileIntA("VRSettings","AppliedPolishVoice",0,ini)!=0)!=o.polishVoice ||
        (GetPrivateProfileIntA("VRSettings","AppliedPolishText",0,ini)!=0)!=o.polishText;
    o.failed=o.failed || GetPrivateProfileIntA("VRSettings","LanguageError",0,ini)!=0;
    ++o.revision;
    Log("[VRSettings] AimIndicator=%u (0=off 1=laser 2=dot; direction preview, not collision)",o.weaponLaser);
    Log("[VRSettings] CinemaMode=%u (0=auto 1=VR 2=cinema; saved preference)",o.cinemaMode);
    Log("[VRSettings] LeftHanded=%d SwapSticks=%d",int(o.leftHanded),int(o.swapSticks));
    Log("[VRSettings] loaded NIS=%d strength=%u SS=%u source=%dx%d voicePL=%d textPL=%d headMove=%d gunLaser=%d",
        int(o.nis),o.nisPercent,o.supersample,g_renderW,g_renderH,int(o.polishVoice),int(o.polishText),int(o.headRelativeMovement),int(o.weaponLaser));
}
static bool StartVrLanguageHelper() {
    if(g_vrLanguageHelper) {
        if(WaitForSingleObject(g_vrLanguageHelper,0)==WAIT_TIMEOUT)return true;
        CloseHandle(g_vrLanguageHelper);g_vrLanguageHelper=nullptr;
    }
    wchar_t game[MAX_PATH]{},system[MAX_PATH]{},ini[MAX_PATH]{};
    if(!GetModuleFileNameW(nullptr,game,MAX_PATH) || !GetSystemDirectoryW(system,MAX_PATH) ||
       !MultiByteToWideChar(CP_ACP,0,g_activeIni,-1,ini,MAX_PATH))return false;
    auto slash=wcsrchr(game,L'\\');if(!slash)return false;*slash=0;
    wchar_t script[MAX_PATH]{};swprintf_s(script,L"%s\\VRSettings\\Apply-Languages.ps1",game);
    if(GetFileAttributesW(script)==INVALID_FILE_ATTRIBUTES)return false;
    FILETIME created{},exit{},kernel{},user{};
    if(!GetProcessTimes(GetCurrentProcess(),&created,&exit,&kernel,&user))return false;
    const uint64_t ticks=(uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime;
    wchar_t executable[MAX_PATH]{},command[2048]{};
    swprintf_s(executable,L"%s\\WindowsPowerShell\\v1.0\\powershell.exe",system);
    swprintf_s(command,L"\"%s\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"%s\" -OwnerPid %lu -OwnerFileTime %llu -IniPath \"%s\"",
        executable,script,GetCurrentProcessId(),ticks,ini);
    STARTUPINFOW startup{sizeof(startup)};startup.dwFlags=STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;
    PROCESS_INFORMATION process{};
    if(!CreateProcessW(executable,command,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,game,&startup,&process))return false;
    CloseHandle(process.hThread);g_vrLanguageHelper=process.hProcess;return true;
}
static void ApplyVrSettingsAction(d2vr_settings::Action action) {
    using namespace d2vr_settings;
    if(action==Action::None)return;
    auto& o=g_vrSettings.Options();const auto previous=o;bool ok=true;
    if(action==Action::PreviewControls){
        o.offer=txvr::controls::preview();
        o.asking=o.manual=o.offer.has_value();
        o.failed=o.offerFailed=false;
        o.share=o.asking?Preferences::Share::None:Preferences::Share::NoControls;
        ++o.revision;
        g_vrSettings.SuspendSurface();
        return;
    }
    if(action==Action::AcceptControls || action==Action::DeclineControls){
        if(!o.asking || !o.offer)return;
        const bool use=action==Action::AcceptControls;
        if(use){
            wchar_t ini[MAX_PATH]{};
            if(!g_activeIni[0] || !MultiByteToWideChar(CP_ACP,0,g_activeIni,-1,ini,MAX_PATH) ||
               !txvr::controls::saveLayout(ini,L"VRSettings",*o.offer)){
                o.offerFailed=true;++o.revision;
                return;
            }
            d2vr_handed::HandMap map;
            map.leftHanded=o.leftHanded=o.offer->left;
            map.swapSticks=o.swapSticks=o.offer->swap;
            g_handed.Request(map);
            o.share=Preferences::Share::Loaded;
        }
        if((use || !o.manual) && !DarknessControls().remember(use))
            Log("[VRSettings] Could not save controls prompt decision");
        const bool manual=o.manual;
        o.offer.reset();
        o.failed=o.asking=o.manual=o.offerFailed=false;
        ++o.revision;
        if(manual)g_vrSettings.SuspendSurface();
        else g_vrSettings.Close();
        return;
    }
    using Profile=txvr::profiles::Id;
    auto saveField=[&](const char* key,unsigned value){
        if(o.profiles.active==Profile::Custom)return VrWrite(key,value);
        char text[7]{};
        return g_activeIni[0] && txvr::profiles::encode(o,text) &&
            WritePrivateProfileStringA("VRSettings",kProfileKeys[unsigned(o.profiles.active)],text,g_activeIni)!=FALSE;
    };
    switch(action) {
    case Action::ProfileCustom:case Action::ProfileArcade:
    case Action::ProfileHybrid:case Action::ProfileSimulation: {
        const auto id=Profile(unsigned(action)-unsigned(Action::ProfileCustom));
        if(o.profiles.active==id)return;
        ok=o.profiles.select(id,o) && VrWrite("GameplayProfile",unsigned(id));
        break;
    }
    case Action::ProfileReset:
        if(!o.profiles.modified(o))return;
        static_cast<txvr::profiles::Values&>(o)=txvr::profiles::defaults(o.profiles.active);
        ok=g_activeIni[0] && WritePrivateProfileStringA("VRSettings",
            kProfileKeys[unsigned(o.profiles.active)],nullptr,g_activeIni)!=FALSE;
        break;
    case Action::WristSide:
        o.wrist=txvr::wrist::Side((unsigned(o.wrist)+1)%3);
        ok=saveField("WristHud",unsigned(o.wrist));
        break;
    case Action::FingerCurl:
        o.fingerCurl=!o.fingerCurl;
        ok=saveField("FingerCurl",o.fingerCurl);break;
    case Action::ReachGrab:
        o.reachGrab=!o.reachGrab;
        ok=saveField("ReachGrab",o.reachGrab);break;
    case Action::ThrowStyle:
        o.throwStyle=txvr::interaction::ThrowMode((unsigned(o.throwStyle)+1)%3);
        ok=saveField("ObjectThrow",unsigned(o.throwStyle));break;
    case Action::ReloadMode:
        o.physicalReload=txvr::reload::Mode((unsigned(o.physicalReload)+1)%3);
        ok=saveField("PhysicalReload",unsigned(o.physicalReload));break;
    case Action::HolsterMode:
        o.holsters=txvr::holsters::Mode((unsigned(o.holsters)+1)%3);
        ok=saveField("Holsters",unsigned(o.holsters));break;
    case Action::FitReset:
    case Action::FitPlus:
    case Action::FitMinus: {
        if(action==Action::FitReset)o.fit={};
        else {
            auto& t=o.fit.role[o.fitRole];
            int* field[]={&t.right,&t.up,&t.forward,&t.pitch,&t.yaw,&o.fit.support};
            const int step=action==Action::FitPlus?1:-1;
            *field[o.fitRow]+=step*(o.fitRow==5?25:1);
            if(!o.fit.valid()){o.fit=previous.fit;return;}
        }
        const auto& a=o.fit.role[0];const auto& b=o.fit.role[1];
        char line[128];
        sprintf_s(line,"%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",a.right,a.up,a.forward,a.pitch,a.yaw,
            b.right,b.up,b.forward,b.pitch,b.yaw,o.fit.support);
        ok=g_activeIni[0] && WritePrivateProfileStringA("VRSettings","HandFitV1",line,g_activeIni)!=FALSE;
        if(ok)d2vr_fit::publish(o.fit);
        break;
    }
    case Action::DotSize:o.dot.size=(o.dot.size+1)%4;ok=VrWrite("DotSize",o.dot.size);break;
    case Action::DotBrightness:o.dot.brightness=(o.dot.brightness+1)%3;ok=VrWrite("DotBrightness",o.dot.brightness);break;
    case Action::DotColor:o.dot.color=(o.dot.color+1)%4;ok=VrWrite("DotColor",o.dot.color);break;
    case Action::ShareControls:{
        const txvr::controls::Layout layout{o.leftHanded,o.swapSticks};
        ok=DarknessControls().publish(layout);
        if(ok)o.offer.reset();
        if(ok)o.share=Preferences::Share::Controls;
        break;
    }
    case Action::ShareGaze:case Action::ClearSharedGaze:{
        using Share=Preferences::Share;
        txeye::Device device{};txvr::Calibration::Ray measured{};XrPosef head{};
        if(!ReadCalibrationGaze(device,measured,head)){o.share=Share::Missing;break;}
        if(!txeye::modelKey(device)){o.share=Share::Unknown;break;}
        const bool reset=action==Action::ClearSharedGaze;
        ok=d2vr_trim::share(g_activeIni,device,reset);
        o.share=reset?Share::Reset:Share::Saved;
        break;
    }
    case Action::CancelCalibration:o.page=4;o.calibration={};o.feedback=Preferences::Feedback::None;break;
    case Action::StartCalibration:
    case Action::ResetCalibration:
    case Action::CapturePoint: {
        using F=Preferences::Feedback;
        using Result=txvr::Calibration::Result;
        txeye::Device d{};txvr::Calibration::Ray measured{},target{};XrPosef head{};
        if(!ReadCalibrationGaze(d,measured,head)) {
            o.feedback=o.page==5?F::Retry:F::Missing;
            break;
        }
        if(action==Action::ResetCalibration) {
            ok=d2vr_trim::save(g_activeIni,d,0,0);o.feedback=F::Reset;break;
        }
        if(action==Action::StartCalibration) {
            o.calibration={};o.calibration.device=d;o.feedback=F::None;o.page=5;break;
        }
        if(o.page!=5)break;
        auto& cal=o.calibration;
        if(d!=cal.device) {o.feedback=F::Restart;o.page=4;cal={};break;}
        if(!TargetRay(g_vrSettings.Surface(),head,cal.count,target)){o.feedback=F::Retry;break;}
        const auto result=cal.add(d,target,measured);
        if(result==Result::Next)o.feedback=F::None;
        else if(result==Result::Retry)o.feedback=F::Retry;
        else {
            if(result==Result::Ready) {
                ok=d2vr_trim::save(g_activeIni,d,cal.right,cal.up);
                if(ok && txeye::modelKey(d)){
                    const bool shared=d2vr_trim::share(g_activeIni,d,false);
                    o.share=shared?Preferences::Share::Saved:Preferences::Share::None;
                    if(!shared)Log("[VRSettings] Local gaze saved, shared profile unavailable");
                }
                o.feedback=F::Saved;
            } else o.feedback=F::Restart;
            o.page=4;cal={};
        }
        break;
    }
    case Action::NisToggle:o.nis=!o.nis;ok=VrWrite("NIS",o.nis);break;
    case Action::NisLess:o.nisPercent=o.nisPercent>=10?o.nisPercent-10:0;ok=VrWrite("NISPercent",o.nisPercent);break;
    case Action::NisMore:o.nisPercent=std::min(100u,o.nisPercent+10);ok=VrWrite("NISPercent",o.nisPercent);break;
    case Action::Supersample: {
#ifdef D2VR_MATCHED_CAPTURE
        const unsigned next=o.requestedScale;
        ok=(next==100 || SupersampleFits(g_vrBaseWidth,g_vrBaseHeight,next)) && VrWrite("Supersampling",next);
        if(ok){o.supersample=next;o.pending=true;}
#else
        ok=false;
#endif
        break;}
    case Action::HeadRelativeMovement:o.headRelativeMovement=!o.headRelativeMovement;ok=VrWrite("HeadRelativeMovement",o.headRelativeMovement);break;
    case Action::WeaponLaser:o.weaponLaser=(o.weaponLaser+1)%3;ok=VrWrite("AimIndicator",o.weaponLaser);break;
    case Action::CinemaMode:o.cinemaMode=(o.cinemaMode+1)%3;ok=VrWrite("CinemaMode",o.cinemaMode);break;
    case Action::TentacleControllerGuide:
        o.tentacleControllerGuide=!o.tentacleControllerGuide;
        ok=VrWrite("TentacleControllerGuide",o.tentacleControllerGuide,"Input");
        if(ok)g_tentacleControllerGuide=o.tentacleControllerGuide;
        break;
    case Action::TentacleButtonThrow:
        o.tentacleButtonThrow=!o.tentacleButtonThrow;
        ok=VrWrite("TentacleButtonThrow",o.tentacleButtonThrow,"Input");
        if(ok)g_tentacleButtonThrow=o.tentacleButtonThrow;
        break;
    // Saved now; the input poll applies the new map at the next moment with
    // both controllers tracked and released (d2vr_handed::Switch).
    case Action::LeftHanded:o.leftHanded=!o.leftHanded;ok=VrWrite("LeftHanded",o.leftHanded);break;
    case Action::SwapSticks:o.swapSticks=!o.swapSticks;ok=VrWrite("SwapSticks",o.swapSticks);break;
    case Action::ScreenHeight: {
        o.screenHeight=NextScreenHeight(o.screenHeight);
        char text[16];sprintf_s(text,"%d",o.screenHeight);
        ok=g_activeIni[0] && WritePrivateProfileStringA("VRSettings","ScreenHeight",text,g_activeIni)!=FALSE;
        if(ok)g_screenHeightCm.store(o.screenHeight,std::memory_order_relaxed);
        break;}
    case Action::ScreenDistance:
        o.screenDistance=NextScreenDistance(o.screenDistance);ok=VrWrite("ScreenDistance",o.screenDistance);
        if(ok)g_cinemaDistanceM=o.screenDistance*.01f;
        break;
    case Action::Voice:case Action::Text: {
        if(!StartVrLanguageHelper()){ok=false;break;}
        if(action==Action::Voice){o.polishVoice=!o.polishVoice;ok=VrWrite("PolishVoice",o.polishVoice);}
        else {o.polishText=!o.polishText;ok=VrWrite("PolishText",o.polishText);}
        o.pending=true;break;}
    case Action::TxrfgFrameGen: {
        auto c=d2vr_txfg::LoadLive();
        c.frameGenMode=(c.frameGenMode+1)%3;
        c.frameGenEnabled=(c.frameGenMode!=d2vr_txfg::FgOff);
        c.profile=d2vr_txfg::ProfileCustom;
        d2vr_txfg::StoreLive(c);ok=d2vr_txfg::SaveDefaultIni(c);
        Log("[VRSettings] TxrfgFrameGen mode=%d (%s) saved=%d",c.frameGenMode,
            c.frameGenMode==2?"Auto":c.frameGenMode==1?"Fixed":"Off",int(ok));
        break;}
    case Action::TxrfgCrossGpu: {
        auto c=d2vr_txfg::LoadLive();c.crossGpuAuto=!c.crossGpuAuto;c.profile=d2vr_txfg::ProfileCustom;
        d2vr_txfg::StoreLive(c);ok=d2vr_txfg::SaveDefaultIni(c);break;}
    case Action::DlssToggle: {
        o.dlssEnabled=!o.dlssEnabled;
        ok=g_activeIni[0] && WritePrivateProfileStringA("Render","DlssMode",o.dlssEnabled?"DLAA":"0",g_activeIni)!=FALSE;
        if(ok)SetDlssLiveOptions(o.dlssEnabled,o.dlssHighPreset,o.dlssJitter);
        Log("[VRSettings] DLAA=%d preset=%s jitter=%d saved=%d",int(o.dlssEnabled),
            o.dlssHighPreset?"K(High)":"F(Low)",int(o.dlssJitter),int(ok));
        break;}
    case Action::DlssPreset: {
        o.dlssHighPreset=!o.dlssHighPreset;
        ok=g_activeIni[0] && WritePrivateProfileStringA("Render","DlssPreset",o.dlssHighPreset?"K":"F",g_activeIni)!=FALSE;
        if(ok)SetDlssLiveOptions(o.dlssEnabled,o.dlssHighPreset,o.dlssJitter);
        Log("[VRSettings] DLAA Preset=%s saved=%d",o.dlssHighPreset?"High(K)":"Low(F)",int(ok));
        break;}
    case Action::DlssJitter: {
        o.dlssJitter=!o.dlssJitter;
        ok=VrWrite("DlssJitter",o.dlssJitter,"Render");
        if(ok)SetDlssLiveOptions(o.dlssEnabled,o.dlssHighPreset,o.dlssJitter);
        Log("[VRSettings] DLAA Jitter=%d saved=%d",int(o.dlssJitter),int(ok));
        break;}
    case Action::TxrfgRestore: {
        d2vr_txfg::LiveConfig c{};d2vr_txfg::ApplyProfilePreset(c,d2vr_txfg::ProfileRecommended);
        d2vr_txfg::StoreLive(c);ok=d2vr_txfg::SaveDefaultIni(c);
        o.dlssEnabled=false;o.dlssHighPreset=true;o.dlssJitter=true;
        if(g_activeIni[0]) {
            ok=WritePrivateProfileStringA("Render","DlssMode","0",g_activeIni)!=FALSE && ok;
            ok=WritePrivateProfileStringA("Render","DlssPreset","K",g_activeIni)!=FALSE && ok;
            ok=VrWrite("DlssJitter",1,"Render") && ok;
        }
        if(ok)SetDlssLiveOptions(false,true,true);
        break;}
    default:break;
    }
    if(ok && action==Action::CinemaMode)g_cinemaOverrideRequest.store(0,std::memory_order_release);
    if(!ok){
        o=previous;
        if(action==Action::CapturePoint){o.page=4;o.calibration={};o.feedback=Preferences::Feedback::None;}
    }
    if(action==Action::LeftHanded || action==Action::SwapSticks) {
        if(ok)o.offer.reset();
        d2vr_handed::HandMap map;map.leftHanded=o.leftHanded;map.swapSticks=o.swapSticks;
        g_handed.Request(map);
        Log("[VRSettings] LeftHanded=%d SwapSticks=%d saved=%d; applies when all controls are released",
            int(o.leftHanded),int(o.swapSticks),int(ok));
    }
    if(ok && previous.wrist!=o.wrist)g_wristEnabled.store(o.wrist!=txvr::wrist::Side::Off);
    o.failed=!ok;++o.revision;
    if(ok){g_vrCinemaMode.store(o.cinemaMode,std::memory_order_release);g_nisMode=o.nis?g_vrNisMode:0;g_nisSharpness=g_foveaSharpness=o.nisPercent*.01f;}
    if(action==Action::WeaponLaser)Log("[VRSettings] AimIndicator=%u saved=%d",o.weaponLaser,int(ok));
    if(action==Action::CinemaMode)Log("[VRSettings] CinemaMode=%u saved=%d (0=auto 1=VR 2=cinema; no expiry)",o.cinemaMode,int(ok));
    Log("[VRSettings] action=%u saved=%d NIS=%d strength=%u SS=%u voicePL=%d textPL=%d headMove=%d gunLaser=%d",unsigned(action),int(ok),int(o.nis),o.nisPercent,o.supersample,int(o.polishVoice),int(o.polishText),int(o.headRelativeMovement),int(o.weaponLaser));
}
