# Handoff: Tentacle aiming and button throw

**Date**: 2026-12-03
**Task ID**: tentacle-player-feedback-20261203
**Role**: SIDE
**Branch**: fix/darkness2-tentacle-player-feedback-20261203
**Worktree**: C:/Users/Trilex/Darkness2VR-tentacle-feedback-20261203
**Baseline**: Public watchdog source `19a1fc7f`

## Goal

Reuse the guarded native grab and release paths. Add optional controller-only
grab aiming with a matching guide, and an optional aimed throw on L1 + L3.
Preserve the gesture and stock inputs by default.

## Candidate

Ready for review. In `Darkness2VR.ini`, set `[Input] TentacleControllerGuide=1`
for a controller-only grab ray and its guide. Set `TentacleButtonThrow=1` for
L1 + L3 with a confirmed held prop. Both default to zero. The button path
changes the release direction and preserves native speed and the fourth
velocity component. It reuses the established native consumers.

- `./build.ps1 -DiagnosticCapture` — PASS, x86 `d3d9.dll`, 1,270,272 bytes.
- DLL SHA-256 `62D2B24216B10481530CE2A7DBE41615D77772650292AEC608CA616117BB6284`.
- INI SHA-256 `5C3766425769AF12D2D7151BB36CF0C330E45901696E94ED313699054F15EAB9`.
- `./test/build_protected_left_aim.ps1` — 449 checks PASS, including controller
  guide placement, gaze override and sample expiry.
- `./test/build_protected_left_throw.ps1` — 1,314 checks PASS, including
  one-shot activation, native target admission, unmodified speed and W,
  gesture release and right-controller independence.
- `git diff --check` — PASS.

The initial compile caught renderer gates referenced before their declarations.
The first throw fixture run caught an assertion inside the existing grab pulse
window. The renderer gates now run at layer submission and the fixture checks
the rejected click after the grab pulse ends. Both checks passed on rerun.

## OpenXR Simulator results

MAIN used the original candidate DLL and the isolated crane checkpoint. Both
private runs exited normally and verified restoration, including the Steam
save and global OpenXR configuration.

- PID 46948 submitted the guide in stereo and acquired the propane cylinder.
  The cylinder stayed attached following an 11.46 degree simulated head
  turn. The simulator moved the controller with the head, so a fixed-hand
  comparison between adjacent targets is still pending.
- The stroke triggered a native release request with a nonzero measured
  motion. The log did not record the final native velocity for that stroke.
- PID 36300 used a locally rebuilt OpenXR Simulator with a simultaneous
  left squeeze and thumbstick-click command. The held cylinder generated
  exactly one native release at speed 100.000 along the controller ray.
  The log recorded `peak=(0.000,0.000,0.000)` and `route=button-aim`.
- The simulator DLL used for the chord has SHA-256
  `217F45603E63E07227D9F6C91BCC3B1AE5C3ED62692BBCED16F9783E788C70E4`.
  The game DLL was identical across both runs. Physical headset acceptance
  and the live L3 + R3 recenter regression are pending.

Evidence directories under `simulator-20261203` are
`chapter-private-throw-release` and `chapter-private-throw-release-chord`.
Look for `held-after-physical-turn.jpg`, `chord-receipt.json`,
`chord-before.jpg`, `chord-after.jpg` and `cleanup-verified.json`.

## VR Settings > Controls

The English and Polish Controls pages now expose the existing left-hand
tentacle aiming guide and L1 + L3 throw as independent toggles. Both read
and write their existing `[Input]` keys in the active `Darkness2VR.ini`.
A successful save applies immediately. A write failure retains the old choice
and reports the error in the panel. With neither key present, both stay off.

- `./build.ps1 -DiagnosticCapture` — PASS, x86 `d3d9.dll`.
  SHA-256 `9D0A121C1E1EECA4C7C8FD9BDEF47DCB284BD96D4054A323FFC5BA1F53159DE3`.
- `./test/build_vr_settings.ps1` — all eight offline suites passed.
  Includes action routing (5,799 checks), actual renderer (2,271),
  host input (65), submission (7,215) and real INI persistence (83).
- `./test/build_protected_left_aim.ps1` and
  `./test/build_protected_left_throw.ps1` — 450 and 1,314 checks passed.
  The guide waits for a new controller-aim sample after it is enabled.
- Live game verification and installer publication are pending for this build.
