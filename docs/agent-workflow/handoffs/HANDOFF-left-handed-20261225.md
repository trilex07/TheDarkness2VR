# Handoff: Left-handed mode and swapped sticks

**Date**: 2026-12-25
**Task ID**: left-handed-20261225
**Role**: SIDE
**Agent**: Claude
**Branch**: claude/left-handed-1225
**Worktree**: current
**Baseline**: audit/open-fixes-20261224 at 9775def3 (not an accepted Steam binary)
**Integration commit**: pending

## Goal
A player can hold the main gun in the left hand and, separately, swap the sticks,
from the mod's own VR settings panel. With both options off nothing changes.

## Status
Ready for Review. Host-tested and tried in the real game with the OpenXR simulator
(both eyes inspected, see Evidence). No headset run. No code change was needed.

## Settings
| Panel row (Controls page) | INI | Default | Applies |
|---|---|---|---|
| Left-handed mode / Tryb leworeczny | `[VRSettings] LeftHanded` | 0 | live |
| Swap sticks / Zamien galki | `[VRSettings] SwapSticks` | 0 | live |

Only the value 1 enables. A change is saved at once and becomes active on the
first input poll with both controllers tracked and every trigger, grip, button
and stick released (the panel may stay open). That poll clears wheel, gesture,
throw, support and haptic state and sends one empty pad.

## One role map
`src/vr_handedness.h`. The game has two fixed native hands; `g_hands[]` was
already used that way, so it is now indexed by ROLE:

- `g_hands[1]` weapon hand = native right hand: slot 0 gun, RT, right arm bones, slash (RB)
- `g_hands[0]` off hand = native left hand: slot 1 gun, LT, left arm bones, grab (LB)

The map is applied only where a controller is read (`LocateTrackedHands`, the
read block of `SyncOpenXRGamepad`), where a device is driven (grip haptic,
adaptive trigger, ammo counter grip space) and for body sides in `GestureButtons`.
Aim, guns, throws, slash, support, menu laser and IK code are unchanged.

| Function | Default | LeftHanded=1 |
|---|---|---|
| Main or two-handed gun: pose, ray, laser/dot, ammo counter, shot haptic | right controller | left |
| Fire main gun (RT) | right trigger | left trigger |
| Second gun of a dual pair, or ADS/secondary fire (LT) | left trigger | right trigger |
| Two-handed support grip | left grip | right grip |
| Tentacle grab, throw, heart pull, aiming guide | left controller, L1 | right controller, R1 |
| Tentacle slash | R1 + swing | L1 + swing |
| A / B (Cross / Circle) | right lower / upper | left lower / upper |
| X / Y (Square / Triangle) | left lower / upper | right lower / upper |
| L1 + stick D-pad chord, R1 + face button chords | as named | off-hand grip, weapon grip |
| Objective gesture (hand at temple) | left hand, left side | right hand, right side |
| Hip reload, double shake | each hand at its own hip | the same |
| VR settings and native menu pointer | right controller | left |

SwapSticks=1 on its own: walking (and L3) on the right stick; turning, jump,
crouch, weapon wheel (R3) on the left stick. The wheel then opens at the hand on
the turning stick. Tentacle button throw uses the off-hand grip + movement stick
click. The hints on the Controls page name the controls of the current choice.

Kept on purpose:
- Menu and view buttons stay on the left controller; Touch has them there only.
- L3+R3 recentre / VR-cinema chord needs both sticks, so it is symmetric.
- LB/RB paging in native menus stays on the physical left/right grip.
- Slash direction stays the real, head-relative swing direction.
- The native one-handed slot swap flag (inventory+0x7B9) is not touched.

## What still looks right-handed
No proven route exists to mirror the arm or gun meshes (bind matrices, winding),
so none was added. With LeftHanded=1 the native right arm, with its right-hand
mesh, follows the left controller and holds the gun there; the left arm follows
the right controller. In the simulator the arms did not cross and no mesh was inside
out; the thumb is on the outer side and the forearm ends in a stump. Bolt, ejection and
reload animation are stock. The two Darkness arms keep their stock screen sides:
the left arm grabs although the right controller commands it.

## Changes
- Added: src/vr_handedness.h, test/vr_handedness_test.cpp, test/build_vr_handedness.ps1
- Modified: src/d3d9.cpp, src/vr_settings.h, src/vr_settings_config.inl,
  src/vr_settings_renderer.inl, src/weapon_wheel_input.inl,
  src/weapon_wheel_renderer.inl, Darkness2VR.ini, README.txt, settings/haptic tests
- Controls page: two rows are split; the hint lines used to overprint the status
  line and the Close button, they now use a smaller font below the rows.
- Separate commits: plain `build.ps1` compiles again (three globals used by
  eye_gaze.inl); three host fixtures that no longer compiled are repaired.
- No row of docs/AUDIT-FIXES-20261224.md is affected.

## Evidence
MSVC x86, host tests only:
- build_vr_handedness: 1359 checks; role map, switch, and the ACTUAL controller
  read block and GestureButtons for all four combinations.
- Off = before: the same default-map expectations were also run against those two
  blocks taken from the baseline source: 346 checks pass.
- located_hand_velocity 4204 (pose, aim, velocity, squeeze, tracking loss per role);
  VR settings: input 5813, renderer 4677 (labels in both languages, nothing
  outside its row), host routing 99 (live switch), preferences 117.
- PS VR2 suite PASS, including shot, slash and lost-controller routing for a
  left-handed player; presenter 16.
- Unchanged regression suites PASS: unarmed trigger D-pad, dual wheel, wheel
  graphics, protected hands / weapon / left aim / left throw, two-hand aim, double
  shake, heart pull, menu pointers, horizon input, head scope, throw compare, aim
  getter, eye tracking, camera feedback.
- On the baseline three suites failed: VR settings (stale tab position, missing
  stubs), protected left throw and controller menu pointer (missing stubs). Only
  fixtures were changed to repair them.
- `build.ps1` and `build.ps1 -DiagnosticCapture` both build.

Simulator, 2026-12-25, real game, DLL built with -DiagnosticCapture, three sessions:
- Off: start, menu, world in both eyes; right controller holds the main gun, left the
  second gun, each moves alone; the right trigger fires no main shot (see below).
- Live switch in the panel: `LeftHanded=1 ... saved=1`, `[Handedness] active: weapon
  hand=left controller, movement=left stick`; ray, guns and hints change at once and
  back. A start with LeftHanded=1 in the INI gives the same state.
- On: main gun, laser and shot on the left controller. Left trigger fires shotgun and
  rifle (`[ProtectedWeaponShot] stage=32 applied=1`), hits are at the left laser.
  Right trigger fires the second gun (stage=33). Two-handed aim with the right grip,
  reload on right X, wheel on the right stick with the right hand, picking up a gun
  with the right grip, slash with the left grip and a swing.
- Swap sticks works live.
- The save's main pistol fired in neither mode, most likely for lack of ammunition.
Seen in both modes, not changed here:
- In native dialogs the trigger is pad A, so it confirms even when the ray points at
  Cancel; only B cancels. The New Game warning about deleting the campaign can be
  accepted this way.
- While the settings panel is open the guns return to the native pose; the laser
  starts slightly beside the muzzle.
Not covered: headset, heart pull and executions, temple and hip gestures, ammo
counter, haptics, FPS.

## Next Steps
1. Headset check: gun and ray agree in the left hand (pistol, dual, two-handed,
   shotgun); support grip with the right hand; crossed arms are not disturbing;
   ammo counter side; haptics and PS VR2 trigger effect on the firing hand; grab,
   throw, slash, heart pull; temple and hip gestures; executions; both menus;
   switching while walking with a held stick; restart keeps the choice.

## Blockers
None for the code. Visual quality of the unmirrored hands needs a headset.

## Notes
`ComboR1*` INI names are historical; the chord follows the weapon-hand grip.
