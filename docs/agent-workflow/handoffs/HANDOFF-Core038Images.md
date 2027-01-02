# Handoff - OpenXR stereo image validation

**Date** 2027-01-02
**Task ID** Core038Images
**Role** SIDE
**Agent** Codex
**Branch** codex/core-pilot-0101
**Worktree** D:/projekty/gaze-0101/darkness2
**Baseline** Recorded accepted Steam e641c9a5. This offline candidate starts at bb2531d.
**Integration commit** Pending MAIN review.

## Goal
Avoid publishing a partial or invalid pair after a failed OpenXR enumeration.

## Status
Ready for review. Offline only.

## Changes and evidence
Read BASELINE.md, FAILED-APPROACHES.md and the audit. EnsureSwapchains in src/d3d9.cpp
checks both list reads, image count changes and every texture. Release partial
resources and back off for 500 ms. Keep the existing five-second delay when no
formats are advertised. No changes to the chosen format, dimensions, stereo
timing, submission policy or input. KeepsSubmittedLayers remains present.

Run python -B tests/test_swapchain_setup.py in an x86 MSVC developer prompt
with OPENXR_SDK set. The test compiles the function body against stub objects.
Thirteen faults passed, including failure on the second eye and a refused
destroy. A null right-eye texture returned true with four live mock objects
on bb2531d and false with zero on this candidate. See ../logs/core038-test.log
and ../logs/core038-compare.log. Release build via build.ps1, no deployment.
DLL SHA-256 96e29f4d3524242dac887107bb010306fcae3703ba370616e54fff4cbbfb0a43.
PDB SHA-256 c42d41b1d7a8eccc954a142f34c385f993807535939e10636c1cafd3e6c07487.
Keep symbols paired by build folder and hash. An earlier build reused the
same PDB identifier from the previous local files.

## Next steps
MAIN should test initial stereo, eye resizing, DLSS/NIS and recovery after
runtime unavailability. Instance-loss recovery is still open.
