// HUD values are copied snapshots. No game pointers are followed while submitting layers.
static QuadAtlas g_wristAtlas("WristHud",txvr::wrist::size,1);
static txvr::wrist::Glance g_wristGlance;
static txvr::wrist::Status g_wristDrawn;
static DWORD g_wristOwner=0;
static void ResetWristHud(){
    g_wristAtlas.Reset();g_wristGlance.reset();g_wristDrawn={};g_wristOwner=0;
}
// Return the controller role only after the wrist layer has actually been submitted.
static int AppendWristHud(const XrCompositionLayerBaseHeader** layers,uint32_t& count,uint32_t limit,
                          XrCompositionLayerQuad& quad){
    using namespace txvr::wrist;
    const auto side=g_vrSettings.Options().wrist;
    const auto stop=[](){g_wristGlance.reset();return -1;};
    constexpr auto tracked=XR_VIEW_STATE_POSITION_TRACKED_BIT|XR_VIEW_STATE_ORIENTATION_TRACKED_BIT;
    if(side==Side::Off || !g_xrSpace || !g_haveViews || !g_inputContext || !g_in3DGameplayMode ||
       (g_trackedFrame.flags&tracked)!=tracked || g_wheelGate.open || g_wheelGate.down ||
       g_vrSettings.Open() || g_reloadMarker.load() || !NativeJackieInputAllowed() ||
       NativeActionMovies() || CinemaSceneThisFrame() || MenuConfirmActiveThisFrame())return stop();
    const auto mapping=g_handed.Current();
    const auto role=mapping.Role(side==Side::Left?0u:1u);
    const auto& hand=g_hands[role];
    NativeGameplaySample owner{};
    if(!g_trackedFrame.id || !hand.gripValid || hand.gripFrame!=g_trackedFrame.id || !CopyNativeGameplay(owner) || !owner.inventory)return stop();
    if(g_wristOwner!=owner.inventory){g_wristOwner=owner.inventory;g_wristGlance.reset();}
    const auto head=HeadCenterPose(g_eyePose[0],g_eyePose[1]);
    const auto look=RotVec(head.orientation,0,0,-1);
    const auto& q=hand.grip.orientation;
    if(!(std::fabs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1.f)<.01f))return stop();
    const auto normal=RotVec(q,mapping.Side(role),0,0);
    const auto offset=RotVec(q,.048f*mapping.Side(role),0,.085f);
    const auto p=hand.grip.position;
    const XrPosef pose{head.orientation,{p.x+offset.x,p.y+offset.y,p.z+offset.z}};
    if(!g_wristGlance.update(side,GetTickCount64(),
        {pose.position.x-head.position.x,pose.position.y-head.position.y,pose.position.z-head.position.z},
        {look.x,look.y,look.z},{normal.x,normal.y,normal.z}) || count>=limit)return -1;
    Status status{};
    status.health=owner.wristHealth;
    WeaponLoadoutSample inventory{};
    if(g_ammoHudEnabled && g_weaponWheelEnabled && CopyWeaponLoadout(inventory,150) &&
       inventory.inventoryOwner==owner.inventory) {
        for(int i=0;i<2;++i){
            const int slot=inventory.loadout.hand[i];
            if(slot<0 || slot>2 || !inventory.held[i] || inventory.held[i]!=inventory.object[slot] ||
               !(i?owner.offHandEquipped:owner.mainHandEquipped))continue;
            status.gun[i]={inventory.handAmmo[i],inventory.handReserve[i],inventory.capacity[i]};
        }
    }
    if(!status.any() || !g_wristAtlas.Ensure() || count>=g_wristAtlas.maxLayers)return -1;
    if(!(status==g_wristDrawn) || !g_wristAtlas.pixels[size*size/2+size/2]){
        paint(g_wristAtlas.pixels.data(),status);g_wristDrawn=status;++g_wristAtlas.revision;
    }
    if(!g_wristAtlas.Publish())return -1;
    g_wristAtlas.Quad(quad,0,g_xrSpace,pose,.115f);
    layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quad);
    return status.gun[1-role].valid()?int(role):-1;
}
