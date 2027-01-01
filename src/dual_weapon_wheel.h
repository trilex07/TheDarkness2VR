#pragma once
#include "txvr_wheel.h"
#include "txvr_holsters.h"
// Physical weapon wheel (hold R3), right stick flicks (up jump / down crouch).
// Pure logic: no Windows, D3D, OpenXR or engine access, host-testable.
//
// Native evidence (DarknessII.exe d46bb6cb...4ec1, see
// docs/research/weapon-wheel-native-inventory.md):
//  - inventory weapon slots: 0 = two-handed, 1 = first one-handed,
//    2 = second one-handed (globals 0x1110258 (bss, 0), 0x10CC248 = 1,
//    0x10CC24C = 2); 8 = empty hand.
//  - native hand index 0 = right/main, 1 = left/off. inventory+0x7B9 swaps
//    which one-handed slot belongs to which hand (native 0x8BE7E0, 0x6FDC2C).
//  - stock pad: DPAD_RIGHT -> two-handed, DPAD_LEFT -> alternates the main
//    hand between the one-handed weapons (headset log 2026-10-31 23:08).
// The wheel only presses stock pad buttons; the game keeps every equip rule.
#include <cmath>
#include <cstdint>

namespace d2vr_wheel {

// Canonical slots. The runtime maps the game's slot ids onto these.
constexpr int kSlotTwoHanded=0, kSlotOneA=1, kSlotOneB=2, kSlotEmpty=8, kSlotOther=9;
constexpr uint16_t kDpadUp=0x0001, kDpadDown=0x0002, kDpadLeft=0x0004, kDpadRight=0x0008;
constexpr uint16_t kL3=0x0040, kR3=0x0080;

// ---------------------------------------------------------------- R3 hold
// Press: R3 is hidden from the game. Held >= kHoldMs: wheels open (R3 never
// reaches the game). Released earlier: a kTapMs R3 pulse is forwarded, so the
// stock R3 action still works on a tap. L3 during the press (recenter chord)
// cancels and leaves both sticks to the chord logic.
struct HoldGate {
    static constexpr uint64_t kHoldMs=220, kTapMs=100;
    enum class Event { None, Open, Commit, Cancel };
    bool down=false, open=false, raw=false;
    uint64_t pressedAt=0, tapUntil=0;
    void Reset() { *this=HoldGate{}; }
    // allowed: gameplay context in which a wheel may be shown.
    // forwardR3 receives whether the game should see R3 this poll.
    Event Update(bool r3,bool l3,bool allowed,uint64_t now,bool& forwardR3) {
        Event event=Event::None;
        const bool pressed=r3 && !down, released=!r3 && down;
        down=r3;
        if(pressed) { raw=l3 || !allowed; pressedAt=now; }
        if(open && (l3 || !allowed)) { open=false; raw=r3; event=Event::Cancel; }
        else if(down && !open && !raw) {
            if(l3 || !allowed) raw=true;
            else if(now-pressedAt>=kHoldMs) { open=true; event=Event::Open; }
        }
        if(released) {
            if(open) { open=false; event=Event::Commit; }
            else if(!raw) tapUntil=now+kTapMs;
            raw=false;
        }
        forwardR3=raw ? r3 : now<tapUntil;
        return event;
    }
};

// ------------------------------------------------------ right stick Y
// Head owns pitch, so the right stick Y never reaches the game in gameplay.
// A flick up fires `up` (jump), a flick down fires `down` (crouch toggle);
// one pulse per flick, rearmed only after the stick returns near centre.
// Within 45 degrees of vertical; more sideways deflection stays a turn.
struct StickFlick {
    static constexpr float kEngage=.75f, kRearm=.30f;
    static constexpr uint64_t kPulseMs=120;
    enum class Dir : uint8_t { None, Up, Down };
    bool armed=true;
    Dir pulse=Dir::None;
    uint64_t pulseUntil=0;
    void Reset() { *this=StickFlick{}; }
    // Returns the direction fired this poll (None otherwise). active receives
    // the direction whose pulse is held this poll.
    Dir Update(float x,float y,bool allowed,uint64_t now,Dir& active) {
        Dir fired=Dir::None;
        if(!(std::isfinite(x) && std::isfinite(y))) x=y=0;
        const float ay=std::fabs(y);
        if(!allowed) { armed=ay<kRearm; pulseUntil=0; }
        else if(armed && ay>=kEngage && std::fabs(x)<=ay) {
            armed=false; fired=pulse=y>0 ? Dir::Up : Dir::Down; pulseUntil=now+kPulseMs;
        }
        if(ay<kRearm) armed=true;
        active=allowed && now<pulseUntil ? pulse : Dir::None;
        return fired;
    }
};

using txvr::wheel::SectorFromOffset;
using txvr::wheel::HandPick;

// --------------------------------------------------------------- loadout
struct Loadout {
    bool valid=false;
    bool owned[3]{};       // saved weapon present in slot 0/1/2
    int hand[2]{8,8};      // canonical slot in native hand 0 (right) / 1 (left); 8 empty, 9 other
    bool swapped=false;    // inventory+0x7B9
    int RightOneHanded() const { return swapped ? kSlotOneB : kSlotOneA; }
    int LeftOneHanded() const { return swapped ? kSlotOneA : kSlotOneB; }
};
// Wheel entries. The game holds at most one two-handed and two one-handed
// weapons; when both one-handed weapons are the same model they are offered
// as "one weapon" and "dual wield" (user request 2026-10-31 23:26).
inline bool IsOneHanded(int slot) { return slot==kSlotOneA || slot==kSlotOneB; }
enum class Kind : uint8_t { Single, Dual, TwoHanded };
struct Item { Kind kind=Kind::Single; int slot=-1; }; // Single: slot, or -1 = either one-handed
struct Menu {
    int count=0;
    Item item[4]{};
    int equipped=-1;
};
inline bool Matches(const Item& it,const Loadout& l) {
    if(!l.valid) return false;
    switch(it.kind) {
    case Kind::TwoHanded: return l.hand[0]==kSlotTwoHanded;
    case Kind::Dual: return IsOneHanded(l.hand[0]) && IsOneHanded(l.hand[1]);
    default: return (it.slot<0 ? IsOneHanded(l.hand[0]) : l.hand[0]==it.slot) && l.hand[1]==kSlotEmpty;
    }
}
inline Menu WeaponMenu(const Loadout& l,bool sameModel) {
    Menu m;
    if(!l.valid) return m;
    int ones[2], n=0;
    for(int slot:{l.RightOneHanded(),l.LeftOneHanded()}) if(l.owned[slot]) ones[n++]=slot;
    if(n==1 || (n==2 && sameModel)) m.item[m.count++]={Kind::Single,n==1 ? ones[0] : -1};
    else for(int i=0;i<n;++i) m.item[m.count++]={Kind::Single,ones[i]};
    if(n==2) m.item[m.count++]={Kind::Dual,-1};
    if(l.owned[kSlotTwoHanded]) m.item[m.count++]={Kind::TwoHanded,kSlotTwoHanded};
    for(int i=0;i<m.count;++i) if(Matches(m.item[i],l)) m.equipped=i;
    return m;
}

// Which stock D-pad button produced which loadout, learned from the native
// hands (headset 2026-10-31 23:20, no two-handed weapon owned: RIGHT -> one
// weapon from slot 1, LEFT -> one weapon from slot 2, DOWN with an empty left
// hand -> dual wield). Keys: 0 two-handed, 1/2 single from that slot, 3 dual.
struct EquipMemory {
    uint16_t button[4]{};
    static int Key(const Loadout& l) {
        if(!l.valid) return -1;
        if(l.hand[0]==kSlotTwoHanded) return 0;
        if(IsOneHanded(l.hand[0]) && IsOneHanded(l.hand[1])) return 3;
        if(IsOneHanded(l.hand[0]) && l.hand[1]==kSlotEmpty) return l.hand[0];
        return -1;
    }
    void Learn(uint16_t pressed,const Loadout& after) { const int k=Key(after); if(k>=0 && pressed) button[k]=pressed; }
};

// Closed-loop equip: press, wait until the native hands change (or
// kSettleMs), re-evaluate; never repeat a button that did nothing from the
// same state; give up after kMaxPresses.
struct Equip {
    static constexpr uint64_t kPulseMs=150, kSettleMs=700;
    static constexpr int kMaxPresses=4;
    enum class Result { Idle, Pending, Done, Failed };
    Item target{}; bool active=false;
    int presses=0, lastHand[2]{-1,-1};
    uint16_t bits=0, tried=0;
    uint64_t pulseUntil=0, settleUntil=0;
    void Start(const Item& it) { *this=Equip{}; target=it; active=true; }
    bool Active() const { return active; }
    // Candidate buttons for the current state, most likely first.
    static int Candidates(const Item& t,const Loadout& l,const EquipMemory& mem,uint16_t out[4]) {
        int n=0;
        auto add=[&](uint16_t b) { for(int i=0;i<n;++i) if(out[i]==b) return; if(b && n<4) out[n++]=b; };
        const bool single=IsOneHanded(l.hand[0]) && l.hand[1]==kSlotEmpty;
        switch(t.kind) {
        case Kind::TwoHanded: add(mem.button[0]); add(kDpadRight); add(kDpadUp); add(kDpadLeft); break;
        case Kind::Dual:
            if(single) { add(mem.button[3]); add(kDpadDown); add(kDpadUp); }
            else { add(mem.button[1]); add(mem.button[2]); add(kDpadRight); add(kDpadLeft); add(kDpadDown); }
            break;
        default: {
            const int s=t.slot;
            if(s>0) add(mem.button[s]);
            else { add(mem.button[1]); add(mem.button[2]); }
            if(l.hand[0]==kSlotEmpty) add(kDpadDown);
            if(s==kSlotOneB) { add(kDpadLeft); add(kDpadRight); } else { add(kDpadRight); add(kDpadLeft); }
            add(kDpadDown);
        } }
        return n;
    }
    Result Step(const Loadout& l,EquipMemory& mem,uint64_t now) {
        if(!active) return Result::Idle;
        if(now<pulseUntil) return Result::Pending;
        if(!l.valid) {
            if(now>=settleUntil+kSettleMs) { active=false; return Result::Failed; }
            return Result::Pending;
        }
        const bool changed=presses && (l.hand[0]!=lastHand[0] || l.hand[1]!=lastHand[1]);
        if(changed) { mem.Learn(bits,l); tried=0; }
        if(Matches(target,l)) { active=false; return Result::Done; }
        if(presses && !changed && now<settleUntil) return Result::Pending;
        if(target.kind==Kind::TwoHanded ? !l.owned[kSlotTwoHanded] : target.slot>0 && !l.owned[target.slot]) {
            active=false; return Result::Failed;
        }
        uint16_t c[4]; const int n=Candidates(target,l,mem,c);
        uint16_t next=0;
        for(int i=0;i<n && !next;++i) if(!(tried&c[i])) next=c[i];
        if(!next || presses>=kMaxPresses) { active=false; return Result::Failed; }
        bits=next; tried|=next; lastHand[0]=l.hand[0]; lastHand[1]=l.hand[1]; ++presses;
        pulseUntil=now+kPulseMs; settleUntil=pulseUntil+kSettleMs;
        return Result::Pending;
    }
    uint16_t Bits(uint64_t now) const { return active && now<pulseUntil ? bits : 0; }
};

// Keep the two inventory slots stable even when the game swaps pistol hands.
struct HolsterInput {
    txvr::holsters::Draw draw;
    txvr::holsters::Motion motion;
    bool owns=false;
    using Slot=txvr::holsters::Slot;
    static Item target(Slot slot) {
        switch(slot) {
        case Slot::PrimaryHip:return {Kind::Single,kSlotOneA};
        case Slot::OtherHip:return {Kind::Single,kSlotOneB};
        case Slot::PrimaryShoulder:return {Kind::TwoHanded,kSlotTwoHanded};
        default:return {Kind::Dual,-1};
        }
    }
    static unsigned mask(const Loadout& l) {
        if(!l.valid)return 0;
        return (l.owned[1]?1u:0u)|(l.owned[2]?2u:0u)|(l.owned[0]?4u:0u)|
            (l.owned[1] && l.owned[2]?8u:0u);
    }
    void cancel(Equip& equip) {
        draw.reset();motion={};
        if(owns) equip={};
        owns=false;
    }
    txvr::holsters::Event update(txvr::holsters::Mode mode,txvr::holsters::Point hand,
                               uint64_t now,const Loadout& l,Equip& equip,
                               txvr::holsters::Point tracked,txvr::holsters::Point forward) {
        if(!equip.Active())owns=false;
        if(mode==txvr::holsters::Mode::Off || !l.valid){cancel(equip);return {};}
        const unsigned available=mask(l);
        if(equip.Active()){
            draw.reset();
            if(owns && equip.target.kind==Kind::Dual && !(available&8u))cancel(equip);
            return {};
        }
        auto event=draw.step(mode,hand,now,available);
        if(event.ready!=Slot::None)motion.anchor(tracked,forward);
        if(event.draw!=Slot::None) {
            if(!motion.confirm(tracked))return {};
            const auto item=target(event.draw);
            if(!Matches(item,l)){equip.Start(item);owns=true;}
        }
        return event;
    }
};

// Pad button names for [Input] CrouchButton / JumpButton / AButton. 0 = OFF.
inline bool ParseCrouchButton(const char* v,uint16_t& bits) {
    struct E { const char* n; uint16_t b; };
    static const E table[]={{"R3",kR3},{"L3",kL3},{"B",0x2000},{"A",0x1000},{"X",0x4000},{"Y",0x8000},
        {"DPAD_UP",kDpadUp},{"DPAD_DOWN",kDpadDown},{"DPAD_LEFT",0x0004},{"DPAD_RIGHT",0x0008},
        {"BACK",0x0020},{"START",0x0010},{"LB",0x0100},{"RB",0x0200},{"OFF",0}};
    if(!v) return false;
    for(const auto& e:table) {
        const char* a=v; const char* b=e.n; bool same=true;
        for(;*a||*b;++a,++b) {
            char x=*a,y=*b; if(x>='a'&&x<='z') x=char(x-32);
            if(x!=y) { same=false; break; }
        }
        if(same) { bits=e.b; return true; }
    }
    return false;
}

} // namespace d2vr_wheel
