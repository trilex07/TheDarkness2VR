# Handoff: Optional TactSuit events
Date 2026-12-26
Task ID bhaptics1226, MAIN, Codex
Branch codex/bhaptics-1226-darkness2, current worktree
Release source 54e4418. Integration pending.
## Goal
Signal the opt-in desktop panel on health loss.
## Status
Ready for Review
## Context Loaded
BASELINE.md, FAILED-APPROACHES.md and audit findings reviewed.
## Changes
src/camera_shake_source.inl and src/vest_signal.h. No offset changes.
## Evidence
See ../logs/darkness2-ship.log and ../release/artifacts/vest/pe.log. Diagnostic build, unchanged export set.
## Next Steps
Community vest test. Keep existing feedback enabled. No gameplay or vest acceptance.

## Native TactSuit integration, 2026-12-27
Supersedes the desktop bridge. The per-game VR setting cycles Off / 25 / 50 / 75 / 100 percent, stored in the user's LocalAppData TrilexVR-Haptics.ini. The optional official SDK 2.7.1 loads on a worker from the proxy-relative TrilexVest folder. No SDK import on the game proxy. Local distribution input vest_app.inc beside vest_signal.h is ignored. Restore from the private build environment before compilation. Without it, the SDK calls are compiled out. The package script checks for their presence.
Validation in D:/projekty/bhaptics-1226/release/artifacts/direct includes real SDK connection tests without a TactSuit, simulated motor data and offline installer fixtures. No gameplay or hardware acceptance. Disable in VR Settings or restore the previous signed installer release for rollback.
