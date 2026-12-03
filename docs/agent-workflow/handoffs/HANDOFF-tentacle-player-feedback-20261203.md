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

## Runtime acceptance pending

The SIDE worktree has no deploy or runtime ownership. The shared lab was
occupied by the Borderlands 3 test. The candidate DLL, PDB and map are in this
worktree. No game files were changed. MAIN acceptance should exercise two
adjacent interactables with the controller fixed and the head rotating, then
compare button and gesture throws and check the L3 + R3 recenter chord.
