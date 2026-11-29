# HANDOFF no-xr-block-20261129

Base: release 1.1.5 source `28337f67` (codex/darkness2-simulator-integration-20261128).

## Problem
Player on a fresh Windows install, EXE SHA256 D9B10FE8...6519 (unknown). Renderer scan bytes identical to ours.
d3d9.log: `SwapChainPresentHook=external-fault-XR-blocked`, `observer=EXTERNAL_FAULT`, OpenXR never started.
Cause: `InstallImagePresent` called `d2vr_present_patch::Identity`, which required an exact EXE SHA, timestamp and image size -> `Fail("SHA/PE/original presentation dispatch mismatch")` latched, closing XR.

## Fix (owner decision: never gate on EXE hash)
- `Identity()` checks only x86 PE, base 0x400000, PE32 magic, size >= 0xAF0000. Exact byte checks at each hook site remain.
- Removed raw SHA compares from QueryPreload, GazeLOD, NativeViewBoundary and native constant copy (their byte/fingerprint checks remain).

## Status
Built with `build.ps1 -DiagnosticCapture`: d3d9.dll SHA256 C73FFEF6CC235A1D6F3515AE42A955849473A5D125E24F42F9D362B4D09136DB.
Not deployed and not tested in game/simulator. On the accepted EXE the behavior is unchanged (all byte checks pass as before).
Next: MAIN simulator smoke test, then installer release.

## Update 2026-11-29 (simulator + release)
- Simulator on D:\Darkness2VR-chapter-lab-20261128 (accepted EXE): XR session running, observer fault=0; lab and saves restored by hash. Log: captures/sim-noxrblock-20261129/d3d9-candidate.log (local).
- Published in installer-1.1.5 as catalog 1.1.34 (TrilexModInstaller branch codex/darkness-noxrblock-20261129, docs/releases/darkness-noxrblock-20261129.md).
- Steam install not changed. Open: player confirmation on EXE D9B10FE8, headset acceptance.
