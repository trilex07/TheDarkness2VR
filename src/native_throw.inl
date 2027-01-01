// Stock DemonArmGrabFireBehavior::event D23972 -> 878930 releases a held
// object. 878930 computes a camera/auto-aim velocity, copies it to stack +60,
// then 879C88 calls cdecl 6DA050(velocity,zero,tolerance). The same stack +60
// reaches physics VT+C4 at 879CEA (mode 2). Redirect only this one comparison,
// after native auto-aim and before physics; retain magnitude, spin and ownership.
// EDI remains the fire receiver throughout this pinned function. The naked
// ABI bridge adds EDI explicitly; no inline C++ assumption about register use.
struct NativeThrowToken {
    ULONGLONG until=0,sequence=0;
    DWORD camera=0,inventory=0,fire=0,entity=0,character=0;
    bool targetSelected=false,targetApplied=false;
    bool manualObject=false;
    bool buttonThrow=false;
    bool targetSolverFailed=false,swingElevationValid=false;
    float swingElevation=0; // normalized measured stroke Y; dimensionless
    float origin[3]{}; // reference-local metres; selector origin only
    float direction[3]{}; // reference-local LH unit aiming direction
    float swingDirection[3]{}; // reference-local LH unit direction of the measured stroke
};
static SRWLOCK g_nativeThrowLock=SRWLOCK_INIT;
static NativeThrowToken g_nativeThrowToken;
static ULONGLONG g_nativeThrowSequence=0;
static bool g_nativeThrowInstalled=false;
static BYTE g_nativeThrowPatch[5]{};
static const BYTE kNativeThrowOriginal[]={0xE8,0xC3,0x03,0xE6,0xFF};
using NativeThrowCompare=int(__cdecl*)(const float*,const float*,float);
static NativeThrowCompare g_nativeThrowCompare=(NativeThrowCompare)0x6DA050;
static void ResetNativeThrow() {
    AcquireSRWLockExclusive(&g_nativeThrowLock);
    g_nativeThrowToken={};
    ReleaseSRWLockExclusive(&g_nativeThrowLock);
}
static bool NativeThrowFireOwnerMatches(void* camera,DWORD inventoryAddress,void* self,DWORD cameraVT=0xFFC7C0,bool protectedPath=false) {
    __try {
        if(!NativeAimOwnerMatches(camera,cameraVT))return false;
        auto avatar=**(BYTE***)((BYTE*)camera+0x30);
        auto inventory=(BYTE*)(uintptr_t)inventoryAddress;
        if(**(BYTE***)(avatar+0x630)!=inventory)return false;
        auto weapon=**(BYTE***)(inventory+0x20C+6*4);
        if(!weapon || *(DWORD*)weapon!=0xFD6E00 || **(BYTE***)(weapon+0x980)!=avatar)return false;
        const DWORD mode=*(DWORD*)(weapon+0xA78);
        if(mode>=4)return false;
        auto parts=*(BYTE**)(weapon+0xA64);
        if(!parts || **(void***)(parts+48*mode+0xC)!=self)return false;
        auto fire=(BYTE*)self;
        return fire && (*(DWORD*)fire==0x1004FE8 || (protectedPath && ProtectedThrowFireOwned(fire))) &&
            *(DWORD*)(fire+4)==0x11126F0 && **(BYTE***)(fire+0x4C)==weapon;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// The pinned release method retains +584 through the comparison and dispatches
// its nonempty reference to75AD20. +590 has separate side effects and stays stock.
static bool ReadNativeThrowTarget(void* self,DWORD entity,bool protectedPath,DWORD& character) {
    character=0;
    __try {
        auto fire=static_cast<BYTE*>(self);
        if(!entity || **(DWORD**)(fire+0x580)!=entity || **(DWORD**)(fire+0x590))return false;
        const auto reference=*(DWORD**)(fire+0x584);
        if(!reference)return false;
        character=*reference;
        return character ? protectedPath : !*((BYTE*)entity+0x24);
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
static void PublishNativeThrow(bool context,bool newGrab,bool requested,d2vr_input::Vec3 velocity,d2vr_input::Vec3 aim={},bool protectedPath=false,bool buttonThrow=false,bool tapThrow=false) {
    XrVector3f origin=g_hands[0].aim.position;
    // Use the actual left aim pose at release, rather than the wrist direction
    // captured at peak swing. The stroke still decides when a throw is valid.
    if(requested && g_hands[0].aimValid) {
        const auto forward=RotVec(g_hands[0].aim.orientation,0,0,-1);
        aim={forward.x,forward.y,forward.z};
    }
    // Gaze or controller aim selects a target. Store the stroke separately
    // so a release without a target follows the measured motion.
    float assist=g_throwTargetAssist ? 1.f : g_throwAimAssist;
    // Taps use the same live aim source as acquisition. The guide always
    // means controller, even on headsets that supply eye tracking.
    const bool tapGaze=tapThrow && g_gazeGrab && !g_tentacleControllerGuide;
    if(requested && g_gazeThrow && !buttonThrow && (!tapThrow || tapGaze)) {
        XrVector3f gaze{};
        XrVector3f gazeOrigin{};
        const bool usedGaze=TentacleGazeWorldRay(gazeOrigin,gaze);
        if(usedGaze)origin=gazeOrigin;
        if(usedGaze) { aim={gaze.x,gaze.y,gaze.z}; assist=g_throwTargetAssist ? 1.f : g_gazeThrowAssist; }
        // Without gaze, aim along the head: at the end of an overhand throw
        // the controller points 30-50 deg down (owner L4 2026-12-08).
        const bool useHead=!tapThrow && !usedGaze && g_throwHeadAim && g_haveViews;
        if(useHead) {
            const auto head=HeadCenterPose(g_eyePose[0],g_eyePose[1]);
            const auto f=RotVec(head.orientation,0,0,-1);
            aim={f.x,f.y,f.z};origin=head.position;
        }
        Log("[GazeThrow] release aim from %s assist=%.2f",usedGaze ? "gaze" : useHead ? "head" : "controller",assist);
    }
    if(!context || newGrab || !g_hands[0].valid || !g_headGeometry || !g_headGeometryReferenceValid) {
        ResetNativeThrow(); return;
    }
    if(!requested) return;
    NativeThrowToken token;
    NativeGameplaySample sample;
    DWORD character=0;
    d2vr_input::Vec3 direction{};
    const float aimLength=d2vr_input::Length(aim);
    // Neither has a stroke: the object follows the aim. A button throw uses the
    // hand, a tap uses gaze or controller aim like a grab.
    const bool direct=buttonThrow || tapThrow;
    const bool directionValid=direct ?
        ((tapThrow || g_hands[0].aimValid) && std::isfinite(aimLength) && aimLength>=.5f && aimLength<=1.5f) :
        d2vr_input::ThrowDirection(velocity,aim,assist,direction);
    if(direct && directionValid)direction={aim.x/aimLength,aim.y/aimLength,aim.z/aimLength};
    // Opposite aim and swing can cancel in the configured blend. An explicit
    // object mode uses one source, so it remains valid even in that case.
    const auto style=g_vrSettings.Options().throwStyle;
    const bool manualCandidate=!direct && style!=txvr::interaction::ThrowMode::Game;
    const bool enabled=protectedPath ? ProtectedThrowAvailable() : (g_nativeLeftAim && g_nativeThrowInstalled);
    if(enabled && (directionValid || manualCandidate) &&
       CopyNativeGameplay(sample) && sample.grabFire && sample.grabEntity &&
       NativeThrowFireOwnerMatches((void*)sample.camera,sample.inventory,(void*)sample.grabFire,0xFFC7C0,protectedPath) &&
       ReadNativeThrowTarget((void*)sample.grabFire,sample.grabEntity,protectedPath,character) &&
       sample.alternateHeldTarget==(character!=0) && (!direct || !character)) {
        const auto release=txvr::interaction::choose(style,
            !character,!direct,{velocity.x,velocity.y,velocity.z},{aim.x,aim.y,aim.z});
        if(!directionValid && !release){ResetNativeThrow();return;}
        if(release) {
            token.manualObject=true;
            direction={release.direction.x,release.direction.y,release.direction.z};
        }
        const auto& q=g_headGeometryReference.orientation;
        const XrQuaternionf inverse={-q.x,-q.y,-q.z,q.w};
        const auto v=RotVec(inverse,direction.x,direction.y,direction.z);
        const float swingSpeed=d2vr_input::Length(velocity);
        const auto swing=direct ? v :
            RotVec(inverse,velocity.x/swingSpeed,velocity.y/swingSpeed,velocity.z/swingSpeed);
        const auto from=RotVec(inverse,origin.x-g_headGeometryReference.position.x,
            origin.y-g_headGeometryReference.position.y,origin.z-g_headGeometryReference.position.z);
        token.origin[0]=from.x;token.origin[1]=from.y;token.origin[2]=-from.z;
        token.direction[0]=v.x; token.direction[1]=v.y; token.direction[2]=-v.z;
        token.swingDirection[0]=swing.x; token.swingDirection[1]=swing.y; token.swingDirection[2]=-swing.z;
        token.camera=sample.camera; token.inventory=sample.inventory;
        token.fire=sample.grabFire; token.entity=sample.grabEntity;
        token.character=character;
        token.buttonThrow=direct;
        token.swingElevationValid=!direct && std::isfinite(swingSpeed) && swingSpeed>=.8f && swingSpeed<=15.f;
        if(token.swingElevationValid)token.swingElevation=velocity.y/swingSpeed;
        token.until=GetTickCount64()+650;
    } else {
        // Unarmed release = stock camera throw with stock auto-aim. Record which gate refused.
        const bool copied=CopyNativeGameplay(sample);
        Log("[NativeThrow] unarmed: enabled=%d direction=%d copied=%d grabFire=%p grabEntity=%p alternate=%d character=%p button=%d",
            int(enabled),int(directionValid),int(copied),(void*)(copied?sample.grabFire:0),(void*)(copied?sample.grabEntity:0),
            int(copied && sample.alternateHeldTarget),(void*)character,int(direct));
    }
    AcquireSRWLockExclusive(&g_nativeThrowLock);
    token.sequence=++g_nativeThrowSequence;
    g_nativeThrowToken=token;
    ReleaseSRWLockExclusive(&g_nativeThrowLock);
    Log("[NativeThrow] request=%llu armed=%d chosenDirection=(%.3f,%.3f,%.3f) peak=(%.3f,%.3f,%.3f) controllerAim=(%.3f,%.3f,%.3f) assist=%.2f fire=%p entity=%p character=%p lifetime=650ms",
        token.sequence,(int)(token.until!=0),token.direction[0],token.direction[1],token.direction[2],velocity.x,velocity.y,velocity.z,aim.x,aim.y,aim.z,assist,(void*)token.fire,(void*)token.entity,(void*)token.character);
}
static bool TryNativeThrowVelocity(void* self,float velocity[4],DWORD cameraVT=0xFFC7C0,bool protectedPath=false,
                                   const void* nativeCharacterReference=nullptr) {
    if(protectedPath ? !ProtectedThrowAvailable() : (!g_nativeLeftAim || !g_nativeThrowInstalled)) return false;
    NativeThrowToken token;
    if(!TryAcquireSRWLockShared(&g_nativeThrowLock)) return false;
    token=g_nativeThrowToken; ReleaseSRWLockShared(&g_nativeThrowLock);
    if(!token.until || GetTickCount64()>=token.until || token.fire!=(DWORD)(uintptr_t)self) return false;
    NativeGameplaySample sample;
    if(!CopyNativeGameplay(sample) || sample.camera!=token.camera || sample.inventory!=token.inventory) return false;
    __declspec(align(16)) float ray[16];
    float original[4],speed=0;
    const bool solverElevation=!token.manualObject && g_throwSolverFailElevation && token.targetSolverFailed &&
        !token.targetApplied && token.swingElevationValid;
    const bool swingFallback=!token.manualObject && g_throwStrokeFallback && !token.buttonThrow && g_throwTargetAssist && !token.targetApplied && !solverElevation;
    const float* releaseDirection=swingFallback ? token.swingDirection : token.direction;
    __try {
        if(!NativeThrowFireOwnerMatches((void*)token.camera,token.inventory,self,cameraVT,protectedPath))return false;
        DWORD character=0;
        if(!ReadNativeThrowTarget(self,token.entity,protectedPath,character) || character!=token.character)return false;
        // ESI is the release method's retained native reference, not a guessed
        // receiver. It remains alive until after75AD20 forwards this same
        // velocity to every body. Do not steer a different acquired character.
        if(nativeCharacterReference) {
            if(*(const DWORD*)nativeCharacterReference!=character)return false;
        } else if(character)return false;
        const float zero[3]{};
        float stableCamera[16];
        if(!d2vr_aim::BuildRayMatrix(StabilizedCameraWorld(reinterpret_cast<const void*>(token.camera),stableCamera),zero,releaseDirection,ray)) return false;
        float directionLength=std::sqrt(ray[8]*ray[8]+ray[9]*ray[9]+ray[10]*ray[10]);
        if(!std::isfinite(directionLength) || directionLength<.5f || directionLength>2.f)return false;
        if(solverElevation) {
            d2vr_input::Vec3 fallback{};
            if(d2vr_input::AimAzimuthSwingElevation({ray[8],ray[9],ray[10]},token.swingElevation,fallback)) {
                ray[8]=fallback.x;ray[9]=fallback.y;ray[10]=fallback.z;directionLength=1.f;
            }
        }
        memcpy(original,velocity,sizeof(original));
        for(int c=0;c<4;++c) if(!std::isfinite(original[c])) return false;
        for(int c=0;c<3;++c) speed+=original[c]*original[c];
        if(!std::isfinite(speed) || speed<1e-10f || speed>1e12f) return false;
        speed=std::sqrt(speed);
        AcquireSRWLockExclusive(&g_nativeThrowLock);
        const bool consume=g_nativeThrowToken.sequence==token.sequence && g_nativeThrowToken.until &&
            GetTickCount64()<g_nativeThrowToken.until;
        if(consume) g_nativeThrowToken={}; // one gesture cannot steer a later object
        ReleaseSRWLockExclusive(&g_nativeThrowLock);
        if(!consume) return false;
        // A scoped native target solver already computed the trajectory from
        // this aim ray. Keep its launch-point/gravity correction intact.
        if(!token.targetApplied)
            for(int c=0;c<3;++c) velocity[c]=ray[8+c]/directionLength*speed;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
    Log("[NativeThrow] APPLIED request=%llu entity=%p character=%p stockVelocity=(%.3f,%.3f,%.3f) swingVelocity=(%.3f,%.3f,%.3f) nativeSpeed=%.3f route=%s",
        token.sequence,(void*)token.entity,(void*)token.character,original[0],original[1],original[2],velocity[0],velocity[1],velocity[2],speed,
        token.manualObject ? "manual-object" : token.buttonThrow ? "button-aim" : token.targetApplied ? "target" : swingFallback ? "stroke" : solverElevation ? "solver-elevation" : "configured");
    return true;
}
static int NativeThrowCompareChecked(void* fire,float* velocity,const float* zero,float tolerance,DWORD cameraVT) {
    TryNativeThrowVelocity(fire,velocity,cameraVT);
    return g_nativeThrowCompare(velocity,zero,tolerance);
}
static int __cdecl NativeThrowCompareBridge(void* fire,float* velocity,const float* zero,float tolerance) {
    return NativeThrowCompareChecked(fire,velocity,zero,tolerance,0xFFC7C0);
}
static __declspec(naked) int __cdecl NativeThrowCompareHook(const float*,const float*,float) {
    __asm {
        push dword ptr [esp+12] // tolerance
        push dword ptr [esp+12] // zero
        push dword ptr [esp+12] // velocity
        push edi               // pinned fire receiver, preserved by cdecl bridge
        call NativeThrowCompareBridge
        add esp,16
        ret                    // original caller cleans its original three args
    }
}
static bool InstallNativeThrowHook() {
    if(!g_nativeLeftAim || !g_nativeAimHookInstalled || g_nativeThrowInstalled) return g_nativeThrowInstalled;
    BYTE* site=(BYTE*)0x879C88;
    __try {
        const BYTE before[]={0x52,0x8D,0x44,0x24,0x68,0x50,0x0F,0x29,0x84,0x24,0x8C,0,0,0};
        const BYTE after[]={0x83,0xC4,0x0C,0x84,0xC0};
        if(memcmp(site,kNativeThrowOriginal,5) || memcmp(site-sizeof(before),before,sizeof(before)) ||
           memcmp(site+5,after,sizeof(after)) || *(DWORD*)(0x1004FE8+0x74)!=0xD23220 ||
           memcmp((void*)0x878955,"\x8B\xF9\x8B\x47\x4C",5) ||
           memcmp((void*)0x6DA050,"\x55\x8B\xEC\x83\xE4\xF0\x8B\x45\x08\x0F\x28\x08",12)) {
            Log("[NativeThrow] unsupported throw velocity site; disabled"); return false;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
    if (!NativeImageWriteAllowed(reinterpret_cast<uintptr_t>(site),5)) return false;
    DWORD old;
    if(!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&old)) return false;
    g_nativeThrowPatch[0]=0xE8;
    const DWORD displacement=(DWORD)(uintptr_t)&NativeThrowCompareHook-(DWORD)(uintptr_t)(site+5);
    memcpy(g_nativeThrowPatch+1,&displacement,4); memcpy(site,g_nativeThrowPatch,5);
    DWORD ignored; VirtualProtect(site,5,old,&ignored); FlushInstructionCache(GetCurrentProcess(),site,5);
    g_nativeThrowInstalled=true;
    Log("[NativeThrow] ordinary held-object physics direction enabled; left swing, native speed/spin; headset trajectory unverified");
    return true;
}
static void RemoveNativeThrowHook() {
    if(!g_nativeThrowInstalled) return;
    BYTE* site=(BYTE*)0x879C88; DWORD old;
    if(memcmp(site,g_nativeThrowPatch,5)==0 && VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&old)) {
        memcpy(site,kNativeThrowOriginal,5); DWORD ignored;
        VirtualProtect(site,5,old,&ignored); FlushInstructionCache(GetCurrentProcess(),site,5);
    }
    g_nativeThrowInstalled=false; ResetNativeThrow();
}
