#include "native_player_camera_owner.h"
static bool g_nativePlayerOwnerAdmitted=false;
static bool g_nativeCinematicAdmitted=false,g_nativeCinematicPlaying=false;
static ULONGLONG g_nativeCinematicFrame=0;
static bool NativeCinematicPlaying() {
    return g_nativeCinematicAdmitted && GetCurrentThreadId()==g_renderThreadId &&
        g_trackedFrame.open && g_trackedFrame.id && g_nativeCinematicFrame==g_trackedFrame.id && g_nativeCinematicPlaying;
}
static void ObserveNativePauseState(void* manager);
static void ObserveNativeActionMovies();
static unsigned NativeActionMovies();
static void TraceNativeCameraShake(DWORD camera,DWORD avatar);
static void UpdateCameraAnimationStabilizer(DWORD camera,DWORD avatar);
static bool ProtectedAimCameraOwned(void* camera);
static DWORD ProtectedAimCameraTable();
static bool PrepareProtectedAimCamera(void* camera);
static void ResetProtectedLeftAim();
static bool ProtectedThrowFireOwned(void* fire);
static bool ProtectedThrowAvailable();
static bool ProtectedLeftAimHeld();
static void PrepareProtectedThrowForCamera(void* camera);
static void ResetProtectedLeftThrow();
static bool ProtectedHandsResourceOwned(void* resource);
static void PrepareProtectedHandsForCamera(void* camera);
static void ResetProtectedHandPoses();
static bool ProtectedWeaponModelOwned(void* model);
static bool ProtectedWeaponFireOwned(void* fire);
static void PrepareProtectedWeaponForCamera(void* camera);
// Pinned stock EXE, x86. C62F50 builds inventory aim; C6300F calls the camera
// matrix getter (thiscall, no stack args, EAX pointer), then reads forward row2
// and origin row3. Replacing ONLY that getter leaves native query filters,
// ignored entities, async callback lifetime and hit smart references intact.
struct NativeAimSnapshot {
    bool valid=false;
    ULONGLONG time=0;
    float origin[3]{},direction[3]{0,0,1};
};
static SRWLOCK g_nativeAimLock=SRWLOCK_INIT;
static NativeAimSnapshot g_nativeAim;
static NativeAimSnapshot g_nativeThrowAim;
static ULONGLONG g_nativeThrowAimUntil=0;
static bool g_nativeAimHookInstalled=false;
static volatile LONG g_nativeAimAppliedAt=0;
static const BYTE kNativeAimOriginal[8]={0x8B,0x82,0x9C,0,0,0,0xFF,0xD0};
static BYTE g_nativeAimPatch[6]{};
#ifdef D2VR_MATCHED_CAPTURE
static bool ReadSelectedHealth(DWORD avatar,uint32_t& health);
#endif
struct NativeGameplaySample {
    ULONGLONG time=0;
    d2vr_input::GrabFeedback grab=d2vr_input::GrabFeedback::Unknown;
    DWORD camera=0,inventory=0,entities[2]{}; // primary/right, secondary/left
    unsigned char firearm[2]{}; // same slots: [0] right, [1] left
    unsigned char shotOwnedMask=0; // native final-consumer reports available
    bool offHandEquipped=false;
    bool mainHandEquipped=false; // inventory+0xB0, slot [0] of the same 12-byte hand stride
    DWORD grabFire=0,grabEntity=0;
#ifdef D2VR_MATCHED_CAPTURE
    DWORD avatarSkinResource=0; // fast hint only; full ownership checked at the packer
    bool nativeTraversal=false;
#endif
    // Character/weapon holds do not use the ordinary prop throw path.
    bool alternateHeldTarget=false;
    int wristHealth=-1;
    unsigned char demonHold=0; // 1 object, 2 character held for an execution
};
static SRWLOCK g_nativeGameplayLock=SRWLOCK_INIT;
static void CaptureWeaponLoadout(BYTE* inventory); // weapon_wheel_input.inl
static volatile LONG g_nativeRegionManager=0;      // last RegionMgr seen by the view owner (render thread)
static NativeGameplaySample g_nativeGameplay;
// Explicit selected-player rejection revokes Jackie-only input until a later
// selected-player callback admits Jackie again. Poll threads retain no object.
static volatile LONG g_nativeJackieInputRejected=0;
static bool NativeJackieInputAllowed() {
    return InterlockedCompareExchange(&g_nativeJackieInputRejected,0,0)==0;
}
static bool CopyNativeGameplay(NativeGameplaySample& out) {
    if(!TryAcquireSRWLockShared(&g_nativeGameplayLock)) return false;
    out=g_nativeGameplay; ReleaseSRWLockShared(&g_nativeGameplayLock);
    return out.camera && GetTickCount64()-out.time<150;
}
static bool NativeTentacleHeadAttachmentAllowed() {
    // Native attachment/character solvers leave the held target in world space.
    // Cancelling only the tentacle's head transform separates the visible pair.
    // Acquisition is Busy too: do not wait for the final attachment to appear.
    NativeGameplaySample sample;
    return CopyNativeGameplay(sample) &&
        sample.grab==d2vr_input::GrabFeedback::Empty && !sample.alternateHeldTarget;
}
static bool NativeHeldActionContext() {
#ifdef D2VR_MATCHED_CAPTURE
    NativeGameplaySample owner;
    return g_imagePreservingInput && g_haveViews && g_in3DGameplayMode &&
        CopyNativeGameplay(owner) && (owner.demonHold==2 || owner.alternateHeldTarget) &&
        ProtectedAimCameraOwned(reinterpret_cast<void*>(owner.camera));
#else
    return false;
#endif
}
static d2vr_input::GrabFeedback ReadNativeGrabFeedback() {
    NativeGameplaySample s;
    return CopyNativeGameplay(s) ? s.grab:d2vr_input::GrabFeedback::Unknown;
}

static void ResetNativeAim() {
    ResetProtectedHandPoses();
    ResetProtectedLeftAim();
    ResetProtectedLeftThrow();
    ResetNativeThrow();
    AcquireSRWLockExclusive(&g_nativeAimLock);
    g_nativeAim={};
    g_nativeThrowAim={}; g_nativeThrowAimUntil=0;
    ReleaseSRWLockExclusive(&g_nativeAimLock);
    InterlockedExchange(&g_nativeAimAppliedAt,0);
    AcquireSRWLockExclusive(&g_nativeGameplayLock); g_nativeGameplay={}; ReleaseSRWLockExclusive(&g_nativeGameplayLock);
#ifdef D2VR_MATCHED_CAPTURE
    InterlockedExchangePointer(&g_nativeHandsSelectedResource,nullptr);
#endif
    ResetNativeWeaponPoses();
}
static bool CopyNativeAim(NativeAimSnapshot& out) {
    if(!TryAcquireSRWLockShared(&g_nativeAimLock)) return false;
    out=g_nativeAim;
    ReleaseSRWLockShared(&g_nativeAimLock);
    return out.valid && GetTickCount64()-out.time<100;
}
static bool ReadNativeAimDirection(float out[3]) {
    NativeAimSnapshot s;
    if(!CopyNativeAim(s) || DWORD(GetTickCount()-DWORD(InterlockedCompareExchange(&g_nativeAimAppliedAt,0,0)))>=100) return false;
    memcpy(out,s.direction,sizeof(s.direction)); return true;
}
static void PublishNativeAim(bool context,const XINPUT_GAMEPAD& gp,
    bool throwRequested=false,bool active=true,bool newGrab=false) {
    NativeAimSnapshot s;
    NativeAimSnapshot previous,throwAim;
    ULONGLONG throwUntil;
    AcquireSRWLockShared(&g_nativeAimLock);
    previous=g_nativeAim; throwAim=g_nativeThrowAim; throwUntil=g_nativeThrowAimUntil;
    ReleaseSRWLockShared(&g_nativeAimLock);
    const auto now=GetTickCount64();
    if(newGrab) { throwAim={}; throwUntil=0; }
    NativeGameplaySample held;
    const bool stockAlternateHold=CopyNativeGameplay(held) && held.alternateHeldTarget;
    if(g_nativeLeftAim && g_nativeAimHookInstalled && context && g_headGeometry &&
       g_headGeometryReferenceValid && g_hands[0].valid && !stockAlternateHold &&
       gp.bLeftTrigger<30 && gp.bRightTrigger<30) {
        const auto& ref=g_headGeometryReference;
        const auto& aim=g_hands[0].aim;
        const XrQuaternionf inverse={-ref.orientation.x,-ref.orientation.y,-ref.orientation.z,ref.orientation.w};
        const auto origin=RotVec(inverse,aim.position.x-ref.position.x,
            aim.position.y-ref.position.y,aim.position.z-ref.position.z);
        const auto forward=RotVec(aim.orientation,0,0,-1);
        const auto direction=RotVec(inverse,forward.x,forward.y,forward.z);
        s.origin[0]=origin.x; s.origin[1]=origin.y; s.origin[2]=-origin.z;
        s.direction[0]=direction.x; s.direction[1]=direction.y; s.direction[2]=-direction.z;
        s.time=now; s.valid=true;
        if(throwRequested) {
            // Preserve the last held-grip ray, before the release wrist motion.
            // Engine query/animation may consume it after the 120ms LB pulse.
            throwAim=previous.valid && now-previous.time<100 ? previous:s;
            throwUntil=now+450;
        }
        if(throwAim.valid && now<throwUntil) { s=throwAim; s.time=now; }
        else { throwAim={}; throwUntil=0; if(!active) s={}; }
    } else {
        // Tracking loss, pause, recenter and trigger ownership cancel the lock.
        throwAim={}; throwUntil=0;
    }
    AcquireSRWLockExclusive(&g_nativeAimLock);
    g_nativeAim=s; g_nativeThrowAim=throwAim; g_nativeThrowAimUntil=throwUntil;
    ReleaseSRWLockExclusive(&g_nativeAimLock);
    if(!s.valid) InterlockedExchange(&g_nativeAimAppliedAt,0);
    if(throwRequested) Log("[NativeAim] throw ray locked=%d for 450ms direction=(%.3f,%.3f,%.3f) triggers=(%u,%u)",
        (int)s.valid,s.direction[0],s.direction[1],s.direction[2],gp.bLeftTrigger,gp.bRightTrigger);
}

static bool NativeAimOwnerMatches(void* self,DWORD cameraVtable=0xFFC7C0) {
    __try {
        // Runtime verified bidirectionally; a shared method address alone is not a type check.
        if(*(DWORD*)self!=cameraVtable &&
           !(cameraVtable==0xFFC7C0 && ProtectedAimCameraOwned(self))) return false;
        auto avatar=**(BYTE***)((BYTE*)self+0x30);
        if(!avatar || *(DWORD*)avatar!=0x1001630) return false;
        if(**(void***)(avatar+0x62C)!=self) return false;
        auto inventory=**(BYTE***)(avatar+0x630);
        return inventory && *(DWORD*)inventory==0xFFCA10 &&
            **(BYTE***)(inventory+0x2A8)==avatar;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static bool CaptureNativeGameplay(void* self) {
    NativeGameplaySample s;
    __try {
        auto avatar=**(BYTE***)((BYTE*)self+0x30);
        auto inventory=**(BYTE***)(avatar+0x630);
        s.camera=(DWORD)(uintptr_t)self; s.inventory=(DWORD)(uintptr_t)inventory;
        s.offHandEquipped=**(DWORD**)(inventory+0xBC)!=0;
        s.mainHandEquipped=**(DWORD**)(inventory+0xB0)!=0;
        CaptureWeaponLoadout(inventory); // own SEH; read-only slot/hand state for the weapon wheels
        // Slot 6 is the left demon arm, confirmed by native BA66E0 and live RTTI.
        auto weapon=**(BYTE***)(inventory+0x20C+6*4);
        if(weapon && *(DWORD*)weapon==0xFD6E00 && **(BYTE***)(weapon+0x980)==avatar) {
            const DWORD mode=*(DWORD*)(weapon+0xA78);
            if(mode<4) {
                auto parts=*(BYTE**)(weapon+0xA64);
                auto fire=**(BYTE***)(parts+48*mode+0xC);
                if(fire && (*(DWORD*)fire==0x1004FE8 || ProtectedThrowFireOwned(fire)) && *(DWORD*)(fire+4)==0x11126F0 &&
                   **(BYTE***)(fire+0x4C)==weapon) {
                    const auto characterRef=*(DWORD**)(fire+0x584);
                    const bool character=characterRef && *characterRef!=0;
                    const bool busy=**(DWORD**)(fire+0x558) || **(DWORD**)(fire+0x580) || **(DWORD**)(fire+0x590) || character;
                    s.grab=busy ? d2vr_input::GrabFeedback::Busy:d2vr_input::GrabFeedback::Empty;
                    s.demonHold=character ? 2 : busy ? 1 : 0;
                    s.grabFire=(DWORD)(uintptr_t)fire;
                    s.grabEntity=**(DWORD**)(fire+0x580);
                    const auto alternateCharacter=*(DWORD**)(fire+0x584);
                    const auto retainedTarget=*(DWORD**)(fire+0x590);
                    s.alternateHeldTarget=(alternateCharacter && *alternateCharacter) ||
                        (retainedTarget && *retainedTarget) ||
                        (s.grabEntity && *((BYTE*)s.grabEntity+0x24));
                    // A character can live solely in +584. Publish the same
                    // held state to the gesture recognizer as to native aim;
                    // otherwise it reacquires or forgets an already held enemy.
                    if(s.alternateHeldTarget)s.grab=d2vr_input::GrabFeedback::Busy;
                }
            }
        }
        for(int hand=0;hand<2;++hand) {
            auto gun=**(BYTE***)(inventory+0xB0+12*hand);
            if(!gun || *(DWORD*)gun!=0x1010E30 || **(BYTE***)(gun+0x980)!=avatar) continue;
            s.firearm[hand]=d2vr::psvr2::ObserveFirearm(gun);
            // Optional haptic metadata must not invalidate the established
            // gameplay/held-target sample on an unsupported weapon layout.
            __try {
                const auto mode=*reinterpret_cast<DWORD*>(gun+0xA78);
                auto parts=*reinterpret_cast<BYTE**>(gun+0xA64);
                if(mode<4 && parts) {
                    auto action=**reinterpret_cast<BYTE***>(parts+48*mode+0xC);
                    if(action && ProtectedWeaponFireOwned(action)) {
                        s.shotOwnedMask|=1u<<hand;
                        if(!s.firearm[hand])s.firearm[hand]=static_cast<unsigned char>(d2vr::psvr2::Firearm::Pistol);
                    }
                }
            } __except(EXCEPTION_EXECUTE_HANDLER){}
            auto entity=**(BYTE***)(gun+0xE0+0x4C); // native A1DA90(0,0)
            if(entity && (*(DWORD*)entity==0xFD6BC0 || ProtectedWeaponModelOwned(entity))) s.entities[hand]=(DWORD)(uintptr_t)entity;
        }
#ifdef D2VR_MATCHED_CAPTURE
        uint32_t health=0;
        if(g_nativePlayerOwnerAdmitted && g_wristEnabled.load() &&
           ReadSelectedHealth(DWORD(uintptr_t(avatar)),health) && health<=10000)
            s.wristHealth=int(health);
        // On the admitted Steam executable D2LadderAction's mount (824036)
        // sets avatar+540 to 6 through 999010. In this traversal mode the
        // native action consumes the stick axes in its own basis.
        if(g_nativePlayerOwnerAdmitted)
            s.nativeTraversal=*reinterpret_cast<const DWORD*>(avatar+0x540)==6;
        __try {
            auto parent=**(BYTE***)(avatar+0x1F8C);
            auto actor=parent && *(DWORD*)parent==0xFFC300 ? **(BYTE***)(parent+0xF8):nullptr;
            auto renderer=actor && *(DWORD*)actor==0xFC5F30 ? **(BYTE***)(actor+8):nullptr;
            auto resource=renderer ? **(BYTE***)(renderer+0x5BC):nullptr;
            if(resource && (*(DWORD*)resource==0xFC2578 || ProtectedHandsResourceOwned(resource)))
                s.avatarSkinResource=(DWORD)(uintptr_t)resource;
        } __except(EXCEPTION_EXECUTE_HANDLER) { s.avatarSkinResource=0; }
#endif
        s.time=GetTickCount64();
    } __except(EXCEPTION_EXECUTE_HANDLER) { s={}; }
    bool published=false;
    if(TryAcquireSRWLockExclusive(&g_nativeGameplayLock)) {
        g_nativeGameplay=s;
#ifdef D2VR_MATCHED_CAPTURE
        InterlockedExchangePointer(&g_nativeHandsSelectedResource,(void*)(uintptr_t)s.avatarSkinResource);
#endif
        ReleaseSRWLockExclusive(&g_nativeGameplayLock);
        published=true;
    }
    static int last=-1;
    const int state=int(s.grab);
    if(s.camera && state!=last) {
        last=state; Log("[NativeGrab] state=%s (558 acquisition / 580 attachment / 584 character / 590 retained target)",
            state==0 ? "unknown":state==1 ? "empty":"busy");
    }
    static bool lastAlternate=false;
    if(s.camera && s.alternateHeldTarget!=lastAlternate) {
        lastAlternate=s.alternateHeldTarget;
        Log("[NativeGrab] alternate character/weapon hold=%d; native aim/velocity override suppressed",
            (int)s.alternateHeldTarget);
    }
    static DWORD lastEntities[2]{};
    if(s.camera && (s.entities[0]!=lastEntities[0] || s.entities[1]!=lastEntities[1])) {
        memcpy(lastEntities,s.entities,sizeof(lastEntities));
        Log("[NativeWeapon] active pistol model primary/right=%p secondary/left=%p",(void*)s.entities[0],(void*)s.entities[1]);
    }
    return published && s.camera!=0;
}
static uint64_t g_nativePlayerViewFrame=0;
static uintptr_t g_nativePlayerViewRenderer=0;
static uint32_t g_nativePlayerViewCamera=0;
static d2vr_player_camera::SelectedOwnerObservation g_selectedOwnerObservation;
#ifdef D2VR_MATCHED_CAPTURE
static uint32_t* ReadSelectedLocalPlayer(uint32_t receiver,uint32_t* out) {
    using Getter=uint32_t*(__thiscall*)(void*,uint32_t*);
    return reinterpret_cast<Getter>(0x964570)(reinterpret_cast<void*>(receiver),out);
}
static void ReleaseSelectedLocalPlayer(uint32_t ref) {
    auto* words=reinterpret_cast<uint32_t*>(ref);
    if(--words[1]+words[2]==0)
        reinterpret_cast<void(__cdecl*)(void*)>(0x402550)(words);
}
#endif
#include "native_hud.inl"
static void ObserveNativeViewOwnerChecked(void* renderer,void* reference,void* manager) {
#ifdef D2VR_MATCHED_CAPTURE
    if(GetCurrentThreadId()!=g_renderThreadId)return;
    UpdateNativeHudForView(renderer,reference,manager);
    PrepareWorldMarkerMovies();
    ObserveNativeActionMovies();
    InterlockedExchange(&g_nativeRegionManager,LONG(reinterpret_cast<uintptr_t>(manager))); // gaze menu pause gate
    g_nativeCinematicFrame=0;
    if(g_nativePlayerOwnerAdmitted && g_nativeImageGuard.enabled && g_imagePreservingPresent)
        ObserveNativePauseState(manager);
    g_nativePlayerViewFrame=0;g_nativePlayerViewRenderer=0;g_nativePlayerViewCamera=0;
    const auto read=[](uint32_t address,uint32_t& value)->bool {
        __try {value=*reinterpret_cast<const uint32_t*>(address);return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    };
    const auto r=uint32_t(reinterpret_cast<uintptr_t>(renderer));
    d2vr_player_camera::CinematicView cinematicView;
    if(g_nativeCinematicAdmitted &&
       d2vr_player_camera::InspectViewContext(r,uint32_t(reinterpret_cast<uintptr_t>(manager)),
           uint32_t(reinterpret_cast<uintptr_t>(reference)),read)==d2vr_player_camera::Status::Matched &&
       d2vr_player_camera::InspectCinematicView(uint32_t(reinterpret_cast<uintptr_t>(manager)),read,cinematicView)) {
        const bool cinematic=cinematicView.TakesCamera();
        static DWORD lastObject=0;static int lastFlags=-1;
        const int flags=int(cinematicView.running)|(int(cinematicView.freeCamera)<<1)|(int(cinematicView.onRails)<<2);
        if(lastObject!=cinematicView.object || lastFlags!=flags) {
            lastObject=cinematicView.object;lastFlags=flags;
            Log("[CinematicView] object=%08X table=%08X running=%d freeCamera=%d onRails=%d takesCamera=%d",cinematicView.object,cinematicView.table,int(cinematicView.running),int(cinematicView.freeCamera),int(cinematicView.onRails),int(cinematic));
        }
        g_nativeCinematicPlaying=cinematic;g_nativeCinematicFrame=g_trackedFrame.id;
        if(g_cinematicTheater) {
            if(CinemaSceneThisFrame())ResetProtectedHandPoses();
            // Owner callback precedes world draws. Update BOTH live/replay params,
            // retaining native stereo/FOV while removing the HMD camera delta.
            const bool previousHead=g_frameEyeParams[0].headGeometry;
            g_frameEyeParamsValid=false;
            for(int e=0;e<2;++e)g_frameEyeParams[e]=BuildEyeParams(e);
            g_frameEyeParamsValid=true;
            if(previousHead!=g_frameEyeParams[0].headGeometry)NativeCameraCaptureChanged();
        }
    }
    if(!g_nativePlayerOwnerAdmitted || !g_imagePreservingInput || !g_protectedGestureActions ||
       !g_nativeImageGuard.enabled || !g_trackedFrame.open || !g_trackedFrame.id || !g_haveViews || !g_in3DGameplayMode ||
       g_submitMode!=4 || g_stereoMode!=1 || !reference)return;
    uint32_t selectedReference=0,selected=0,avatar=0;
    NativeCameraFields fields{};
    if(!r || r>UINT32_MAX-0x3f4 || !read(r+0x3f4,selectedReference) || !selectedReference ||
       !read(selectedReference,selected) || !ReadSelectedRenderCamera(reinterpret_cast<void*>(selected),renderer,fields))return;
    const auto consume=[&](const d2vr_player_camera::Owner& owner) {
        avatar=owner.avatar;
        if(NativeAimOwnerMatches(reinterpret_cast<void*>(owner.camera)) &&
           CaptureNativeGameplay(reinterpret_cast<void*>(owner.camera))) {
            TraceNativeCameraShake(owner.camera,owner.avatar);
            UpdateCameraAnimationStabilizer(owner.camera,owner.avatar);
            // The distinct +18C getter's strong reference owns this avatar here.
            PrepareProtectedAimCamera(reinterpret_cast<void*>(owner.camera));
            PrepareProtectedThrowForCamera(reinterpret_cast<void*>(owner.camera));
            PrepareProtectedHandsForCamera(reinterpret_cast<void*>(owner.camera));
            PrepareProtectedWeaponForCamera(reinterpret_cast<void*>(owner.camera));
            g_nativePlayerViewFrame=g_trackedFrame.id;g_nativePlayerViewRenderer=r;
            g_nativePlayerViewCamera=owner.camera;
            ObserveGazeLodOwner(renderer);
        }
    };
    const auto status=d2vr_player_camera::WithSelectedLocalPlayer(r,
        uint32_t(reinterpret_cast<uintptr_t>(manager)),uint32_t(reinterpret_cast<uintptr_t>(reference)),
        read,ReadSelectedLocalPlayer,ReleaseSelectedLocalPlayer,consume,ProtectedAimCameraTable());
    g_selectedOwnerObservation.Observe(g_trackedFrame.id,r,status);
    if(g_selectedOwnerObservation.SupersedesFallback(g_trackedFrame.id,r)) {
        const bool accepted=g_nativePlayerViewFrame==g_trackedFrame.id;
        if(!accepted)ResetNativeAim();
        InterlockedExchange(&g_nativeJackieInputRejected,accepted?0:1);
    }
    static unsigned reports=0;
    if(++reports<=3 || reports%600==0)
        Log("[ProtectedViewOwner] frame=%llu renderer=%p manager=%p nativeAvatar=%08X status=%u accepted=%d; selected RegionMgr local-player getter, balanced strong reference, EXE unchanged",
            g_trackedFrame.id,renderer,manager,avatar,unsigned(status),int(g_nativePlayerViewFrame==g_trackedFrame.id));
#else
    (void)renderer;(void)reference;(void)manager;
#endif
}
static void __cdecl ObserveNativeViewOwner(void* renderer,void* reference,void* manager) {
    const DWORD error=GetLastError();ObserveNativeViewOwnerChecked(renderer,reference,manager);SetLastError(error);
}
static void ObserveSelectedPlayerCamera(void* renderer) {
#ifdef D2VR_MATCHED_CAPTURE
    if(!g_nativePlayerOwnerAdmitted || !g_imagePreservingInput || !g_protectedGestureActions ||
       !g_nativeImageGuard.enabled || GetCurrentThreadId()!=g_renderThreadId)return;
    NativeGameplaySample selectedOwner;
    if(g_nativePlayerViewFrame==g_trackedFrame.id && g_nativePlayerViewRenderer==reinterpret_cast<uintptr_t>(renderer) &&
       CopyNativeGameplay(selectedOwner) && selectedOwner.camera==g_nativePlayerViewCamera)return;
    if(g_selectedOwnerObservation.SupersedesFallback(g_trackedFrame.id,
        uint32_t(reinterpret_cast<uintptr_t>(renderer))))return;
    const auto read=[](uint32_t address,uint32_t& value)->bool {
        __try {value=*reinterpret_cast<const uint32_t*>(address);return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    };
    d2vr_player_camera::Owner owner;
    const auto status=d2vr_player_camera::Inspect(uint32_t(reinterpret_cast<uintptr_t>(renderer)),read,owner,
        ProtectedAimCameraTable());
    if(status==d2vr_player_camera::Status::Matched && NativeAimOwnerMatches(reinterpret_cast<void*>(owner.camera))) {
        CaptureNativeGameplay(reinterpret_cast<void*>(owner.camera));
        PrepareProtectedAimCamera(reinterpret_cast<void*>(owner.camera));
        PrepareProtectedThrowForCamera(reinterpret_cast<void*>(owner.camera));
        PrepareProtectedHandsForCamera(reinterpret_cast<void*>(owner.camera));
        PrepareProtectedWeaponForCamera(reinterpret_cast<void*>(owner.camera));
    }
    else if(TryAcquireSRWLockExclusive(&g_nativeGameplayLock)) {
        g_nativeGameplay={};
        InterlockedExchangePointer(&g_nativeHandsSelectedResource,nullptr);
        ReleaseSRWLockExclusive(&g_nativeGameplayLock);
    }
    static unsigned reports=0;
    if(++reports<=3 || reports%600==0) {
        Log("[ProtectedPlayerOwner] status=%u renderer=%p avatar=%08X camera=%08X inventory=%08X; read-only ownership observation, native aim/throw/pose hooks unchanged",
            unsigned(status),renderer,owner.avatar,owner.camera,owner.inventory);
        if(status!=d2vr_player_camera::Status::Matched) {
            const auto trace=d2vr_player_camera::TraceRenderer(uint32_t(reinterpret_cast<uintptr_t>(renderer)),read);
            Log("[ProtectedPlayerOwnerRoute] rendererTable=%08X renderCamera=%08X contextRef=%08X context=%08X contextTable=%08X getterCC=%08X fovOverrideRef=%08X fovOverride=%08X sceneRef=%08X; pinned-renderer fields only, no getter calls or admission change",
                trace.rendererTable,trace.camera,trace.contextReference,trace.context,trace.contextTable,
                trace.contextGetter,trace.overrideReference,trace.overrideAvatar,trace.sceneReference);
        }
    }
#else
    (void)renderer;
#endif
}
static float* NativeAimMatrixChecked(void* self,DWORD cameraVtable) {
    using Getter=float*(__thiscall*)(void*);
    // Same receiver and same verified ABI as the original direct virtual call.
    const auto getter=*(Getter*)((BYTE*)*(void**)self+0x9C);
    float* original=getter(self);
    const bool owner=NativeAimOwnerMatches(self,cameraVtable);
    if(owner) CaptureNativeGameplay(self);
    NativeGameplaySample held;
    // A failed or stale branch read must not apply a controller ray to an
    // unidentified native target (notably during enemy acquisition).
    if(owner && (!CopyNativeGameplay(held) || held.camera!=(DWORD)(uintptr_t)self ||
                 held.alternateHeldTarget)) return original;
    NativeAimSnapshot snapshot;
    if(!original || !CopyNativeAim(snapshot) || !owner) return original;
    __declspec(align(16)) static thread_local float result[16];
    if(!d2vr_aim::BuildRayMatrix(original,snapshot.origin,snapshot.direction,result)) return original;
    InterlockedExchange(&g_nativeAimAppliedAt,LONG(GetTickCount()));
    static ULONGLONG lastLog=0;
    const auto now=GetTickCount64();
    if(now-lastLog>1000) {
        lastLog=now;
        Log("[NativeAim] left ray applied origin=(%.3f,%.3f,%.3f) forward=(%.3f,%.3f,%.3f); engine collision query retained",
            result[12],result[13],result[14],result[8],result[9],result[10]);
    }
    return result;
}
static float* __fastcall NativeAimMatrix(void* self,void*) {
    return NativeAimMatrixChecked(self,0xFFC7C0);
}
static bool InstallNativeAimHook() {
    if((!g_nativeLeftAim && !g_nativeWeaponPose) || g_nativeAimHookInstalled) return g_nativeAimHookInstalled;
    BYTE* site=(BYTE*)0xC63009;
    __try {
        if((uintptr_t)GetModuleHandleW(nullptr)!=0x400000 ||
           memcmp(site,kNativeAimOriginal,8)!=0 ||
           *(DWORD*)(0xFFC7C0+0x9C)!=0x504810 ||
           memcmp((void*)0x504810,"\x8D\x81\x80\0\0\0\xC3",7)!=0) {
            Log("[NativeAim] unsupported image/call site; disabled"); return false;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
    if (!NativeImageWriteAllowed(reinterpret_cast<uintptr_t>(site),6)) return false;
    DWORD old=0;
    if(!VirtualProtect(site,6,PAGE_EXECUTE_READWRITE,&old)) return false;
    g_nativeAimPatch[0]=0xB8; g_nativeAimPatch[5]=0x90;
    const DWORD fn=(DWORD)(uintptr_t)&NativeAimMatrix;
    memcpy(g_nativeAimPatch+1,&fn,4); memcpy(site,g_nativeAimPatch,6);
    DWORD ignored; VirtualProtect(site,6,old,&ignored); FlushInstructionCache(GetCurrentProcess(),site,6);
    g_nativeAimHookInstalled=true;
    Log("[NativeAim] experimental left-hand ray hook installed; requires tracking/reference, tracked left hand and grip/holding intent; triggers restore stock aim");
    return true;
}
static void RemoveNativeAimHook() {
    if(!g_nativeAimHookInstalled) return;
    BYTE* site=(BYTE*)0xC63009; DWORD old;
    if(memcmp(site,g_nativeAimPatch,6)==0 && VirtualProtect(site,6,PAGE_EXECUTE_READWRITE,&old)) {
        memcpy(site,kNativeAimOriginal,6); DWORD ignored;
        VirtualProtect(site,6,old,&ignored); FlushInstructionCache(GetCurrentProcess(),site,6);
    }
    g_nativeAimHookInstalled=false;
}
