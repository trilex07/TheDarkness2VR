// Optional gesture adapter. Only emits the existing gamepad reload action.
// Inventory and actual reload timing remain owned by the game.
static void PollPhysicalReload(XINPUT_GAMEPAD& gp,bool focused) {
    using namespace txvr::reload;
    const auto mode=g_vrSettings.Options().physicalReload;
    if(mode==Mode::Off){if(g_physicalReload.phase()!=Phase::Neutral)StopPhysicalReload();return;}
    const auto now=GetTickCount64();
    const auto& off=g_hands[0];const auto& main=g_hands[1];
    constexpr auto tracked=XR_VIEW_STATE_POSITION_TRACKED_BIT|XR_VIEW_STATE_ORIENTATION_TRACKED_BIT;
    NativeGameplaySample owner{};
    WeaponLoadoutSample inventory{};
    if(!focused || !g_haveViews || !g_inputContext || !g_weaponWheelEnabled ||
       !g_in3DGameplayMode || g_wheelGate.down || g_wheelGate.open || g_wheelEquip.Active() ||
       !off.gripValid || !main.aimValid || (g_trackedFrame.flags&tracked)!=tracked ||
       !(off.squeeze<.25f && main.squeeze<.25f) || gp.bLeftTrigger>=30 || gp.bRightTrigger>=30 ||
       gp.wButtons || MenuConfirmActive() || !CopyNativeGameplay(owner) ||
#ifdef D2VR_MATCHED_CAPTURE
       owner.nativeTraversal ||
#endif
       !owner.mainHandEquipped || owner.offHandEquipped || owner.alternateHeldTarget ||
       owner.grab!=d2vr_input::GrabFeedback::Empty || owner.demonHold ||
       !CopyWeaponLoadout(inventory,150) || !inventory.held[0] || inventory.held[1]) {
        StopPhysicalReload();return;
    }
    const int slot=inventory.loadout.hand[0];
    if(slot<0 || slot>2 || inventory.held[0]!=inventory.object[slot] ||
       inventory.loadout.hand[1]!=d2vr_wheel::kSlotEmpty) {StopPhysicalReload();return;}
    using Icon=d2vr_weapon_icons::Icon;
    const auto icon=IconForSlot(inventory,slot);
    const auto kind=static_cast<d2vr::psvr2::Firearm>(owner.firearm[0]);
    if(icon==Icon::Revolver || icon==Icon::SawnOff || kind==d2vr::psvr2::Firearm::Charged) {
        StopPhysicalReload();return;
    }
    const bool tube=icon!=Icon::Striker && (icon==Icon::Shotgun || icon==Icon::M1887 ||
        kind==d2vr::psvr2::Firearm::Shotgun);
    const auto head=HeadCenterPose(g_eyePose[0],g_eyePose[1]);
    const float yaw=ComputeHorizontalYaw(head.orientation);
    const auto palm=d2vr_fit::pose(0,off.grip,false).position;
    const auto body=RotVec({0,-std::sin(yaw*.5f),0,std::cos(yaw*.5f)},
        palm.x-head.position.x,palm.y-head.position.y,palm.z-head.position.z);
    const auto gun=d2vr_fit::pose(1,main.aim,true);
    const auto& q=gun.orientation;
    const auto local=RotVec({-q.x,-q.y,-q.z,q.w},
        palm.x-gun.position.x,palm.y-gun.position.y,palm.z-gun.position.z);
    Frame f{};
    f.enabled=true;f.time=now;f.mode=mode;f.weapon=inventory.held[0];
    f.feed=tube?Feed::Tube:Feed::Box;
    f.rounds=inventory.handAmmo[0];f.reserve=inventory.handReserve[0];f.capacity=inventory.capacity[0];
    f.hand={local.x,local.y,local.z};
    f.pouchDistance=distance({body.x*g_handed.Current().Side(0),body.y,-body.z},{.22f,-.46f,.16f});
    Geometry geometry;
    if(slot==0){geometry.well.z=-.16f;geometry.slide.z=tube?-.32f:-.15f;}
    if(tube)geometry.slide.y=-.04f;
    const auto event=g_physicalReload.step(f,geometry);
    if(event==Event::Cancelled){StopPhysicalReload();return;}
    if(event!=Event::None) {
        g_reloadCueUntil=now+60;
        Log("[PhysicalReload] slot=%d event=%d rounds=%d reserve=%d",slot,int(event),f.rounds,f.reserve);
    }
    if(event==Event::Request)g_reloadPressUntil=now+120;
    if(event==Event::Confirmed)g_reloadPressUntil=0;
    if(now<g_reloadPressUntil)gp.wButtons|=XINPUT_GAMEPAD_X;
    const auto stage=g_physicalReload.phase();
    g_reloadMarker.store(stage==Phase::Carry?(tube?2u:1u):stage==Phase::Extract?3u:
        stage==Phase::Slide || stage==Phase::Rack?4u:0u);
}
