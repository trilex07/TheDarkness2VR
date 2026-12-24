# Handoff: Keep the last native layers after a swapchain timeout

**Date**: 2026-12-24
**Task ID**: decoupled-last-layers-20261224
**Role**: SIDE
**Branch**: fix/decoupled-last-layers
**Baseline**: codex/steam-fg-dlaa-1212 at 3ad05db
**Integration commit**: pending

## Goal
A timed-out swapchain wait must not replace the layers kept for gap slots.

## Status
Ready for Review

## Context
DecoupledPresenterThreadProc submits a fallback copy of the last layers when copyOk is false, then stored
its own empty proj/pviews as the last layers. The following gap slots submitted a projection with viewCount 0,
which xrEndFrame rejects, until the next completed native frame.

## Changes
- src/xr_decoupled_presenter.h: KeepsSubmittedLayers
- src/d3d9.cpp: guard the stored layers; a fallback now counts as repeated instead of native
- tests/test_xr_decoupled_presenter.cpp

## Evidence
- test_xr_decoupled_presenter: 16 checks pass (mingw-w64 x64 under Wine).
- The guard is unit tested; the presenter loop itself is covered by code review only.
No MSVC build, no game launch and no headset run.

## Next Steps
1. MAIN: build.ps1 and the usual offline tests with MSVC x86.
2. MAIN: check native/repeated in the [XRAuto] log line under GPU load.
