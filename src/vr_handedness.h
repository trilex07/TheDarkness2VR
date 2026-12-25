#pragma once
// Central role map for left-handed play. Pure logic: no Windows, OpenXR or
// engine access, host-testable.
//
// The game has two fixed native hands: native hand 0 = right/main (slot 0 gun,
// RT, right arm bones, slash on RB) and native hand 1 = left/off (slot 1 gun,
// LT, left arm bones, grab on LB). The mod indexes everything it derives from a
// controller by ROLE, never by physical side:
//   role 1 (WeaponHand) drives the native right hand,
//   role 0 (OffHand)    drives the native left hand.
// HandMap is the only place that says which physical controller plays a role.
// Physical controllers keep the OpenXR order: 0 = left, 1 = right.
#include <atomic>
#include <cstdint>

namespace d2vr_handed {
constexpr unsigned OffHand=0, WeaponHand=1;
constexpr unsigned LeftController=0, RightController=1;

struct HandMap {
    bool leftHanded=false; // weapon hand on the left controller
    bool swapSticks=false; // movement on the right stick, turning on the left
    // Role -> controller. The mapping is its own inverse.
    unsigned Controller(unsigned role) const { return leftHanded ? 1u-(role&1u) : (role&1u); }
    unsigned Role(unsigned controller) const { return Controller(controller); }
    // Sticks (and their clicks L3/R3) follow their own switch, so a player can
    // keep movement on the left while the gun is in the left hand.
    unsigned MoveStick() const { return swapSticks ? RightController : LeftController; }
    unsigned TurnStick() const { return swapSticks ? LeftController : RightController; }
    // Body side of a role: +1 = player's right, -1 = player's left. Mirrors
    // holster/temple gesture zones and the wheel offset.
    float Side(unsigned role) const { return Controller(role)==RightController ? 1.f : -1.f; }
    float TurnSide() const { return TurnStick()==RightController ? 1.f : -1.f; }
    // Face buttons: A/B sit on the weapon hand, X/Y on the off hand.
    unsigned FaceAB() const { return Controller(WeaponHand); }
    unsigned FaceXY() const { return Controller(OffHand); }
    unsigned Bits() const { return (leftHanded ? 1u:0u) | (swapSticks ? 2u:0u); }
    static HandMap FromBits(unsigned bits) { HandMap m; m.leftHanded=(bits&1u)!=0; m.swapSticks=(bits&2u)!=0; return m; }
    bool operator==(const HandMap& o) const { return Bits()==o.Bits(); }
    bool operator!=(const HandMap& o) const { return !(*this==o); }
};

// Native menus page with LB/RB, which is a direction, not a hand job: keep the
// left grip on LB there. `pad` carries role grips (LB off hand, RB weapon hand).
template<class Word> Word MenuShoulders(HandMap map,Word pad,Word lb,Word rb) {
    const bool left=(pad&(map.leftHanded ? rb : lb))!=0,right=(pad&(map.leftHanded ? lb : rb))!=0;
    return Word((left ? lb : 0) | (right ? rb : 0));
}

// A changed map takes effect only when nothing is held on either tracked
// controller. A trigger, grip or stick that is down belongs to the old map; if
// the map changed under it, its release would arrive at the other native hand.
// Writes happen on the input poll; render code may read Current() at any time.
class Switch {
    std::atomic<unsigned> active_{0},requested_{0};
public:
    HandMap Current() const { return HandMap::FromBits(active_.load(std::memory_order_acquire)); }
    HandMap Requested() const { return HandMap::FromBits(requested_.load(std::memory_order_acquire)); }
    bool Pending() const { return Current()!=Requested(); }
    void Start(HandMap map) { requested_.store(map.Bits(),std::memory_order_release); active_.store(map.Bits(),std::memory_order_release); }
    void Request(HandMap map) { requested_.store(map.Bits(),std::memory_order_release); }
    // True exactly once per change: the caller must then clear gesture, aim,
    // throw, support, wheel and haptic state before the next poll.
    bool Commit(bool bothTrackedAndNeutral) {
        if(!bothTrackedAndNeutral || !Pending())return false;
        active_.store(requested_.load(std::memory_order_acquire),std::memory_order_release);
        return true;
    }
};
} // namespace d2vr_handed
