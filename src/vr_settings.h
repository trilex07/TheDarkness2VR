#pragma once
#include "vest_signal.h"
#include "vr_menu_pointer.h"
#include "adaptive_fps.h"
#include "txvr_calibration.h"
#include "txvr_reticle.h"
#include "hand_fit.h"
#include "txvr_holsters.h"
#include "txvr_reload.h"
#include "txvr_interaction.h"
#include "txvr_reach.h"
#include "txvr_fingers.h"
#include "txvr_wrist.h"
#include "txvr_profiles.h"
#include "txvr_pad_faces.h"
#include "txvr_control_exchange.h"

namespace d2vr_settings {
constexpr int Width=640,Height=360;
// One layout drives drawing and hit testing. Coordinates belong to the actual
// compositor quad, never the native game's unknown menu surface.
struct Rect {
    int x,y,w,h;
    bool Contains(int px,int py)const{return px>=x && py>=y && px<x+w && py<y+h;}
};
inline Rect ModeRect(unsigned i){return {32+int(i)*192,144,176,56};}
constexpr Rect VestRect{366,10,250,44};
constexpr Rect CloseRect{480,276,128,48};
// Reacquisition must see release before accepting a new toggle edge.
class ToggleAction {
    bool armed_=false;
public:
    bool Update(bool active,bool down) {
        if(!active){armed_=false;return false;}
        if(!down){armed_=true;return false;}
        if(!armed_)return false;
        armed_=false;return true;
    }
};
inline bool Neutral(bool tracked,uint16_t buttons,float lt,float rt,float lx,float ly,
                    float rx,float ry,float leftGrip,float rightGrip) {
    const float values[]={lt,rt,lx,ly,rx,ry,leftGrip,rightGrip};
    for(float v:values)if(!std::isfinite(v))return false;
    return tracked && !buttons && lt>=0 && rt>=0 && lt<=.05f && rt<=.05f &&
        leftGrip>=0 && rightGrip>=0 && leftGrip<=.15f && rightGrip<=.15f &&
        std::hypot(lx,ly)<=.15f && std::hypot(rx,ry)<=.15f;
}
enum class Action {None,NisToggle,NisLess,NisMore,Supersample,Voice,Text,HeadRelativeMovement,WeaponLaser,CinemaMode,
    TentacleControllerGuide,TentacleButtonThrow,
    TxrfgFrameGen,TxrfgCrossGpu,DlssToggle,DlssPreset,DlssJitter,TxrfgRestore,
    LeftHanded,SwapSticks,ScreenHeight,ScreenDistance,DotSize,DotBrightness,DotColor,StartCalibration,
    CapturePoint,ResetCalibration,CancelCalibration,FitMinus,FitPlus,FitReset,HolsterMode,ReloadMode,ThrowStyle,ReachGrab,FingerCurl,WristSide,
    ProfileCustom,ProfileArcade,ProfileHybrid,ProfileSimulation,ProfileReset,ShareGaze,ClearSharedGaze,ShareControls,PreviewControls,AcceptControls,DeclineControls};
// Flat menu and cinema screen, in centimetres: height against the eyes, distance from them.
inline int NextScreenHeight(int cm) {
    constexpr int steps[]={0,-10,-20,-30,-40,20,10};
    for(unsigned i=0;i<7;++i)if(steps[i]==cm)return steps[(i+1)%7];
    return 0;
}
inline bool ScreenHeightValid(int cm){return cm>=-40 && cm<=20 && cm%10==0;}
inline unsigned NextScreenDistance(unsigned cm){return cm>=300 || cm<150?150:cm/50*50+50;}
inline bool ScreenDistanceValid(unsigned cm){return cm>=150 && cm<=300;}
inline bool SupersampleFits(unsigned width,unsigned height,unsigned percent) {
    const auto size=txvr::display::resolution(width,height,percent,{4096,4096},16000000);
    return size.w>=640 && size.h>=480;
}
struct Preferences : txvr::profiles::Values {
    txvr::profiles::Bank profiles{};
    unsigned profileReturn=0,shareReturn=4,requestedScale=100;
    txvr::hints::Family pads[2]{};
    unsigned page=0,nisPercent=20,supersample=100,cinemaMode=0;
    bool nis=true,polishVoice=false,polishText=false,pending=false,failed=false;
    bool headRelativeMovement=false;
    bool tentacleControllerGuide=false,tentacleButtonThrow=false;
    bool leftHanded=false,swapSticks=false;
    int screenHeight=0;unsigned screenDistance=200; // cm
    bool throwShortcutsConfigured=false;
    bool gazeForThrow=true,gazeForGrab=true,headFallback=true; // read-only aim policy
    bool tentacleTapThrow=false; // INI only; changes the help line
    bool dlssEnabled=false,dlssHighPreset=true,dlssJitter=true;
    unsigned weaponLaser=0; // 0 Off, 1 Laser, 2 Dot; legacy WeaponLaser INI is fallback only
    txvr::Reticle dot{};
    txvr::hands::Profile fit{};
    unsigned fitRole=1,fitRow=0;
    txvr::Calibration calibration{};
    enum class Share {None,Saved,Reset,Missing,Unknown,Controls,Loaded,NoControls} share=Share::None;
    std::optional<txvr::controls::Layout> offer;
    bool asking=false,manual=false,offerFailed=false;
    enum class Feedback {None,Retry,Restart,Saved,Reset,Missing} feedback=Feedback::None;
    uint64_t revision=1;
};
inline Rect TabRect(unsigned i){return {24+int(i)*150,66,144,42};}
inline Rect SettingRect(unsigned i){return {24,120+int(i)*46,592,40};}
inline Rect OptSettingRect(unsigned i){return {24,116+int(i)*38,592,34};}
inline Rect ScreenRect(bool distance){return {distance?324:24,230,292,34};}
inline Rect ControlRect(unsigned i){return {24,116+int(i)*32,592,30};}
// The first two control rows hold two settings each; the right part is narrower.
inline Rect HalfRect(const Rect& r,bool right){return {right?r.x+348:r.x,r.y,right?r.w-348:340,r.h};}
constexpr Rect ReachToggle{24,122,592,42};
constexpr Rect ReloadEntry{137,276,122,48},ThrowEntry{365,276,107,48};
constexpr Rect HolsterEntry{24,276,106,48},HolsterToggle{24,70,592,46};
constexpr Rect FingerToggle{24,318,242,38};
constexpr Rect FitEntry{266,276,92,48},FitRole{24,10,295,44},FitReset{328,10,142,44},FitBack{480,10,136,44};
inline Rect FitStep(unsigned row,bool plus){return {plus?532:24,65+int(row)*42,84,38};}
constexpr Rect WristEntry{24,10,174,44},WristToggle{24,75,324,48};
inline Rect GazeButton(int i){return {24+200*i,230,192,34};}
constexpr Rect ProfileShareRect{402,295,214,48};
constexpr Rect ShareControlsRect{24,133,292,52},LoadControlsRect{324,133,292,52};
constexpr Rect UseControls{24,228,292,56},KeepControls{324,228,292,56};
constexpr Rect ShareSave{24,198,292,52},ShareClear{324,198,292,52};
constexpr Rect ProfileResetRect{308,10,162,44};
inline Rect ProfileField(unsigned i){return {24+int(i%2)*300,124+int(i/2)*56,292,48};}
constexpr Rect AimRect{206,10,148,44};
constexpr Rect CancelRect{480,302,128,44};
inline Rect PointRect(unsigned step) {
    constexpr int x[]={320,100,540,320,320},y[]={180,180,180,76,282};
    return step<5?Rect{x[step]-27,y[step]-27,54,54}:Rect{};
}
inline bool TargetRay(const d2vr_menu::Surface& surface,const XrPosef& head,unsigned step,txvr::Calibration::Ray& out) {
    using namespace d2vr_menu::detail;
    double h[4],s[4];
    if(step>=5 || !Pose(head,h) || !Pose(surface.pose,s) || !(surface.width>0 && surface.height>0))return false;
    const auto r=PointRect(step);
    const auto shift=Rotate(s,{((r.x+27.)/Width-.5)*surface.width,(.5-(r.y+27.)/Height)*surface.height,0});
    const auto& p=surface.pose.position;
    h[0]=-h[0];h[1]=-h[1];h[2]=-h[2];
    const auto v=Rotate(h,Add(shift,{p.x-head.position.x,p.y-head.position.y,p.z-head.position.z}));
    const auto n=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);
    if(!(n>.05) || !Finite(v))return false;
    out={float(v.x/n),float(v.y/n),float(v.z/n)};
    return txvr::Calibration::valid(out);
}
class Panel {
    d2vr_menu::Capture capture_;
    d2vr_menu::Navigation navigation_;
    d2vr_menu::Surface surface_;
    d2vr_menu::Actions pointer_;
    d2vr_menu::Aim aim_;
    bool open_=false,presented_=false,lease_=false,entry_=false;
    XrPosef entryHead_{};
    Preferences preferences_;
    uint64_t identity_=0;
    uint64_t inputFrame_=0;
public:
    bool Open()const{return open_;}
    bool Visible()const{return open_||entry_;}
    bool Entry()const{return entry_;}
    Preferences& Options(){return preferences_;}
    const Preferences& Options()const{return preferences_;}
    void ShowEntry(bool enabled,const XrPosef& head,XrSpace space) {
        if(open_)return;
        if(!enabled){if(entry_)Close();return;}
        if(entry_ && surface_.space==space)return;
        if(!Toggle(head,space))return;
        entryHead_=head;open_=false;entry_=true;lease_=false;
        surface_.width=.64f;surface_.height=.08f;surface_.cursor={0,0,Width,80};
        surface_.pose.position.y-=.48f;
    }
    bool Presented()const{return presented_;}
    // Follow the same quad as the native menu. Rendering and laser hit tests
    // consume this exact surface; no independently latched head-space offset.
    void AnchorMenu(const XrPosef& pose,float width,float height,XrSpace space) {
        double q[4];
        if(!Visible() || surface_.space!=space || !d2vr_menu::detail::Pose(pose,q) ||
           !std::isfinite(width) || !std::isfinite(height) || width<=0 || height<=0)return;
        surface_.pose=pose;
        if(entry_) {
            const auto offset=d2vr_menu::detail::Rotate(q,{0,-height*.43,.015});
            surface_.pose.position.x+=float(offset.x);
            surface_.pose.position.y+=float(offset.y);
            surface_.pose.position.z+=float(offset.z);
            surface_.width=width*.4f;surface_.height=surface_.width/8;
        } else {
            surface_.width=width*.8f;surface_.height=surface_.width*9/16;
        }
    }
    const d2vr_menu::Surface& Surface()const{return surface_;}
    const d2vr_menu::Actions& Pointer()const{return pointer_;}
    const d2vr_menu::Aim& Aim()const{return aim_;}
    void Close(){
        if(preferences_.asking){
            preferences_.offer.reset();
            preferences_.asking=preferences_.manual=preferences_.offerFailed=false;
            ++preferences_.revision;
        }
        if(preferences_.page==5){preferences_.page=4;preferences_.calibration={};++preferences_.revision;}open_=entry_=presented_=false;inputFrame_=0;capture_.Reset();navigation_.Reset();pointer_={};}
    void SuspendSurface(){presented_=false;inputFrame_=0;capture_.Reset();pointer_={};}
    bool Toggle(const XrPosef& head,XrSpace space) {
        if(open_){Close();return false;}
        entry_=false;
        double q[4];if(!space || !d2vr_menu::detail::Pose(head,q))return false;
        // Latch a level, world-anchored panel in front of the current head.
        // This is also the exact pose later supplied to XrCompositionLayerQuad.
        const auto forward=d2vr_menu::detail::Rotate(q,{0,0,-1});
        const double length=std::hypot(forward.x,forward.z);
        if(length<.1)return false;
        const double yaw=std::atan2(-forward.x,-forward.z);
        surface_={};surface_.identity=++identity_;if(!identity_)surface_.identity=++identity_;
        surface_.space=space;surface_.width=1.28f;surface_.height=.72f;
        surface_.cursor={0,0,Width,Height};
        surface_.pose.orientation={0,float(std::sin(yaw*.5)),0,float(std::cos(yaw*.5))};
        surface_.pose.position={head.position.x+float(forward.x/length*1.5),
            head.position.y,head.position.z+float(forward.z/length*1.5)};
        capture_.Reset();navigation_.Reset();pointer_={};inputFrame_=0;
        open_=lease_=true;presented_=false;return true;
    }
    // A panel that failed submission must not retain a clickable surface.
    void Submitted(bool success){if(Visible()){presented_=success;if(!success)Close();}}
    // Return ownership of XR controls only after release/neutral, including on
    // close or tracking loss. This never changes physical keyboard/gamepad data.
    bool OwnInput(bool neutral) {
        if(open_)lease_=true;
        else if(neutral)lease_=false;
        return lease_;
    }
    bool InputPointer(const d2vr_menu::Aim& aim) {
        if(!Visible())return false;
        if(!aim.frame || !aim.menu || !aim.tracked || aim.space!=surface_.space){Close();return false;}
        // Several controller polls can share one XR frame. Preserve hover and
        // capture, but never dispatch a click twice or erase the visible dot.
        if(aim.frame==inputFrame_){pointer_.press=pointer_.release=false;return false;}
        if(aim.frame<inputFrame_){SuspendSurface();return false;}
        inputFrame_=aim.frame;
        const bool wasCaptured=pointer_.captured;pointer_={};
        surface_.frame=aim.frame;
        if(navigation_.Update(surface_,aim,wasCaptured).back){Close();return false;}
        if(!presented_)return false; // Back can cancel an opening/pending panel
        pointer_=capture_.Update(surface_,aim);
        aim_=aim;
        return pointer_.press;
    }
    void Input(const d2vr_menu::Aim& aim,d2vr_adaptive::Mode& mode) {
        if(!InputPointer(aim))return;
        const auto& hit=pointer_.hit;
        if(CloseRect.Contains(hit.x,hit.y)){Close();return;}
        for(unsigned i=0;i<3;++i)if(ModeRect(i).Contains(hit.x,hit.y))
            mode=static_cast<d2vr_adaptive::Mode>(i);
    }
    Action InputSettings(const d2vr_menu::Aim& aim) {
        if(entry_ && preferences_.offer && aim.tracked && aim.menu && aim.frame &&
           aim.space==surface_.space && !aim.back && aim.trigger<.3f && Toggle(entryHead_,surface_.space)){
            preferences_.asking=true;
            ++preferences_.revision;
            return Action::None;
        }
        if(!InputPointer(aim))return Action::None;
        if(entry_){Toggle(entryHead_,surface_.space);return Action::None;}
        const auto hit=pointer_.hit;
        if(preferences_.asking){
            if(UseControls.Contains(hit.x,hit.y))return Action::AcceptControls;
            if(KeepControls.Contains(hit.x,hit.y))return Action::DeclineControls;
            return Action::None;
        }
        if(preferences_.page==12){
            if(FitBack.Contains(hit.x,hit.y)){
                preferences_.page=preferences_.shareReturn;++preferences_.revision;return Action::None;
            }
            if(ShareControlsRect.Contains(hit.x,hit.y))return Action::ShareControls;
            if(LoadControlsRect.Contains(hit.x,hit.y))return Action::PreviewControls;
            if(ShareSave.Contains(hit.x,hit.y))return Action::ShareGaze;
            if(ShareClear.Contains(hit.x,hit.y))return Action::ClearSharedGaze;
            return Action::None;
        }
        if(preferences_.page<4 && WristEntry.Contains(hit.x,hit.y)){
            preferences_.profileReturn=preferences_.page;
            preferences_.page=11;++preferences_.revision;return Action::None;
        }
        if(preferences_.page==11) {
            if(FitBack.Contains(hit.x,hit.y)){
                preferences_.page=preferences_.profileReturn;++preferences_.revision;return Action::None;
            }
            if(ProfileShareRect.Contains(hit.x,hit.y)){
                preferences_.share=Preferences::Share::None;
                preferences_.shareReturn=11;preferences_.page=12;++preferences_.revision;return Action::None;
            }
            if(ProfileResetRect.Contains(hit.x,hit.y) && preferences_.profiles.modified(preferences_))
                return Action::ProfileReset;
            constexpr Action choices[]={Action::ProfileCustom,Action::ProfileArcade,Action::ProfileHybrid,Action::ProfileSimulation};
            constexpr Action fields[]={Action::ReloadMode,Action::HolsterMode,Action::ReachGrab,
                Action::ThrowStyle,Action::FingerCurl,Action::WristSide};
            for(unsigned i=0;i<4;++i)if(TabRect(i).Contains(hit.x,hit.y))return choices[i];
            for(unsigned i=0;i<6;++i)if(ProfileField(i).Contains(hit.x,hit.y))return fields[i];
            return Action::None;
        }
        if(preferences_.page==4 && WristEntry.Contains(hit.x,hit.y)){
            preferences_.page=10;++preferences_.revision;return Action::None;
        }
        if(preferences_.page==10) {
            if(FitBack.Contains(hit.x,hit.y)){preferences_.page=4;++preferences_.revision;return Action::None;}
            return WristToggle.Contains(hit.x,hit.y)?Action::WristSide:Action::None;
        }
        if(preferences_.page==4 && ThrowEntry.Contains(hit.x,hit.y)){
            preferences_.page=9;++preferences_.revision;return Action::None;
        }
        if(preferences_.page==9) {
            if(FitBack.Contains(hit.x,hit.y)){preferences_.page=4;++preferences_.revision;return Action::None;}
            if(ReachToggle.Contains(hit.x,hit.y))return Action::ReachGrab;
            return HolsterToggle.Contains(hit.x,hit.y)?Action::ThrowStyle:Action::None;
        }
        if(preferences_.page==4 && ReloadEntry.Contains(hit.x,hit.y)){
            preferences_.page=8;++preferences_.revision;return Action::None;
        }
        if(preferences_.page==8) {
            if(FitBack.Contains(hit.x,hit.y)){preferences_.page=4;++preferences_.revision;return Action::None;}
            return HolsterToggle.Contains(hit.x,hit.y)?Action::ReloadMode:Action::None;
        }
        if(preferences_.page==4 && HolsterEntry.Contains(hit.x,hit.y)){
            preferences_.page=7;++preferences_.revision;return Action::None;
        }
        if(preferences_.page==7) {
            if(FitBack.Contains(hit.x,hit.y)){preferences_.page=4;++preferences_.revision;return Action::None;}
            return HolsterToggle.Contains(hit.x,hit.y)?Action::HolsterMode:Action::None;
        }
        if(preferences_.page==4 && FitEntry.Contains(hit.x,hit.y)){
            preferences_.page=6;++preferences_.revision;return Action::None;
        }
        if(preferences_.page==6) {
            if(FitBack.Contains(hit.x,hit.y)){preferences_.page=4;++preferences_.revision;return Action::None;}
            if(FitRole.Contains(hit.x,hit.y)){preferences_.fitRole^=1;++preferences_.revision;return Action::None;}
            if(FingerToggle.Contains(hit.x,hit.y))return Action::FingerCurl;
            if(FitReset.Contains(hit.x,hit.y))return Action::FitReset;
            for(unsigned row=0;row<6;++row)for(bool plus:{false,true})
                if(FitStep(row,plus).Contains(hit.x,hit.y)){
                    preferences_.fitRow=row;return plus?Action::FitPlus:Action::FitMinus;
                }
            return Action::None;
        }
        if(preferences_.page==5) {
            if(CancelRect.Contains(hit.x,hit.y))return Action::CancelCalibration;
            return PointRect(preferences_.calibration.count).Contains(hit.x,hit.y)?Action::CapturePoint:Action::None;
        }
        if(AimRect.Contains(hit.x,hit.y)) {
            preferences_.page=4;preferences_.feedback=Preferences::Feedback::None;++preferences_.revision;return Action::None;
        }
        if(VestRect.Contains(hit.x,hit.y)){trilex_vest::cycle();++preferences_.revision;return Action::None;}
        if(CloseRect.Contains(hit.x,hit.y)){Close();return Action::None;}
        for(unsigned i=0;i<4;++i)if(TabRect(i).Contains(hit.x,hit.y)) {
            preferences_.page=i;++preferences_.revision;return Action::None;
        }
        if(preferences_.page==4) {
            if(OptSettingRect(0).Contains(hit.x,hit.y))return Action::DotSize;
            if(OptSettingRect(1).Contains(hit.x,hit.y))return Action::DotBrightness;
            if(OptSettingRect(2).Contains(hit.x,hit.y))return Action::DotColor;
            if(GazeButton(0).Contains(hit.x,hit.y))return Action::StartCalibration;
            if(GazeButton(1).Contains(hit.x,hit.y)){
                preferences_.share=Preferences::Share::None;
                preferences_.shareReturn=4;preferences_.page=12;++preferences_.revision;return Action::None;
            }
            if(GazeButton(2).Contains(hit.x,hit.y))return Action::ResetCalibration;
        } else if(preferences_.page==0) {
            if(OptSettingRect(0).Contains(hit.x,hit.y))return Action::NisToggle;
            if(OptSettingRect(1).Contains(hit.x,hit.y))return hit.x<320?Action::NisLess:Action::NisMore;
            if(OptSettingRect(2).Contains(hit.x,hit.y)){
                preferences_.requestedScale=txvr::display::slider(hit.x,252,600);
                return Action::Supersample;
            }
            if(ScreenRect(false).Contains(hit.x,hit.y))return Action::ScreenHeight;
            if(ScreenRect(true).Contains(hit.x,hit.y))return Action::ScreenDistance;
        } else if(preferences_.page==1) {
            if(SettingRect(0).Contains(hit.x,hit.y))return Action::Voice;
            if(SettingRect(1).Contains(hit.x,hit.y))return Action::Text;
        } else if(preferences_.page==2) {
            if(HalfRect(ControlRect(0),true).Contains(hit.x,hit.y))return Action::SwapSticks;
            if(HalfRect(ControlRect(1),true).Contains(hit.x,hit.y))return Action::LeftHanded;
            constexpr Action controls[]={Action::HeadRelativeMovement,Action::WeaponLaser,
                Action::CinemaMode,Action::TentacleControllerGuide,Action::TentacleButtonThrow};
            for(unsigned i=0;i<sizeof(controls)/sizeof(controls[0]);++i)
                if(ControlRect(i).Contains(hit.x,hit.y))return controls[i];
        } else if(preferences_.page==3) {
            if(OptSettingRect(0).Contains(hit.x,hit.y))return hit.x<320?Action::TxrfgFrameGen:Action::TxrfgCrossGpu;
            if(OptSettingRect(1).Contains(hit.x,hit.y))return hit.x<320?Action::DlssToggle:Action::DlssPreset;
            if(OptSettingRect(2).Contains(hit.x,hit.y))return hit.x<320?Action::DlssJitter:Action::TxrfgRestore;
        }
        return Action::None;
    }

};
// A thin compositor quad between the actual aim origin and its finite menu hit.
// Its long local +Y axis follows the ray; +Z faces the current head. A collinear
// head/ray has no visible segment, so retain the hit dot instead of a bad basis.
inline bool Laser(const d2vr_menu::Surface& surface,const d2vr_menu::Aim& aim,
                  const XrPosef& head,XrPosef& pose,XrExtent2Df& size){
    using namespace d2vr_menu;
    Hit hit;double q[4];
    if(!Project(surface,aim,hit)||!hit.inside||!detail::Pose(head,q)||
       hit.distance<=.04||hit.distance>10)return false;
    const detail::V origin{aim.pose.position.x,aim.pose.position.y,aim.pose.position.z};
    detail::V y{hit.point.x-origin.x,hit.point.y-origin.y,hit.point.z-origin.z};
    const double length=std::sqrt(y.x*y.x+y.y*y.y+y.z*y.z);
    if(!std::isfinite(length)||length<=.04)return false;
    y=detail::Scale(y,1/length);
    const double beamLength=length-.022;
    const auto center=detail::Add(origin,detail::Scale(y,.02+beamLength*.5));
    const detail::V view{head.position.x-center.x,head.position.y-center.y,head.position.z-center.z};
    auto x=detail::Cross(y,view);
    const double widthBasis=std::sqrt(x.x*x.x+x.y*x.y+x.z*x.z);
    if(!std::isfinite(widthBasis)||widthBasis<1e-5)return false;
    x=detail::Scale(x,1/widthBasis);const auto z=detail::Cross(x,y);
    // Unit quaternion from the orthonormal column basis (x,y,z).
    double a,b,c,w;const double trace=x.x+y.y+z.z;
    if(trace>0){const double s=std::sqrt(1+trace)*2;
        w=s*.25;a=(y.z-z.y)/s;b=(z.x-x.z)/s;c=(x.y-y.x)/s;}
    else if(x.x>y.y&&x.x>z.z){const double s=std::sqrt(1+x.x-y.y-z.z)*2;
        a=s*.25;b=(y.x+x.y)/s;c=(z.x+x.z)/s;w=(y.z-z.y)/s;}
    else if(y.y>z.z){const double s=std::sqrt(1+y.y-x.x-z.z)*2;
        a=(y.x+x.y)/s;b=s*.25;c=(z.y+y.z)/s;w=(z.x-x.z)/s;}
    else {const double s=std::sqrt(1+z.z-x.x-y.y)*2;
        a=(z.x+x.z)/s;b=(z.y+y.z)/s;c=s*.25;w=(x.y-y.x)/s;}
    XrPosef result{{float(a),float(b),float(c),float(w)},
        {float(center.x),float(center.y),float(center.z)}};
    if(!detail::Pose(result,q))return false;
    pose=result;size={.002f,float(beamLength)};return true;
}
}
