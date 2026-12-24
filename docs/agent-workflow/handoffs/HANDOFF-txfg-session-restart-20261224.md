# Handoff: Resume TXRFG after an OpenXR session restart

**Date**: 2026-12-24
**Task ID**: txfg-session-restart-20261224
**Role**: SIDE
**Branch**: audit/open-fixes-20261224
**Baseline**: codex/steam-fg-dlaa-1212 at 3ad05db
**Integration commit**: pending

## Goal
Frame generation must return when the same session goes STOPPING then READY.

## Status
Ready for Review

## Context
PumpXR calls TxrfgXrRuntime::Close on STOPPING. Close cleared the Configure binding, but EnsureSwapchains only
calls Configure when the size changes, so TXRFG stayed off without a log line until a resize or game restart.
A failed initialization was also never retried after a geometry change.

## Changes
- src/txfg_xr_runtime.h: Close frees resources and keeps the binding; Configure clears initFailed_ on any geometry change
- tests/test_txfg_d3d11_bridge.cpp: section 4c, session restart and retry after a failed swapchain creation

## Evidence
- Section 4c fails on the old header and passes on the new one (mingw-w64 x64 under Wine, stub txfg.h).
- The pinned TXRFG 5aab7a2 was not available, so its real synthesis was not exercised.
No MSVC build, no game launch and no headset run.

## Next Steps
1. MAIN: rebuild and rerun the test against TXRFG 5aab7a2 (Win32 /MD).
2. MAIN: with TXRFG on, force STOPPING then READY and look for a second event=txrfg_initialized.
