# Handoff: OpenXR startup
**Date** 2027-01-02
**Task ID** Core028VDXR
**Role** SIDE
**Agent** Codex
**Branch** codex/core-pilot-0101
**Worktree** D:/projekty/gaze-0101/darkness2
**Baseline** Accepted e641c9a5. This side candidate builds on b932f92.
**Integration commit** Pending MAIN review.

## Goal
Use a running registered headset runtime on the first attempt.
## Status
Ready for Review
## Context Loaded
- [x] BASELINE.md
- [x] FAILED-APPROACHES.md
- [x] D2-03 and retry tests
## Changes
The Core runtime helper, xr_start_retry.h and d3d9.cpp select the running
Streamer and keep an external override. Only log manifest filenames.
## Evidence
No offsets changed. ../logs/core028-x86.ps1 and core028-x86.log cover
the policy, a missing runtime and a delayed fake headset via the Win32 loader.
## Next Steps
Verify first launch with a connected headset before release.
## Blockers
No physical acceptance yet.
## Notes
No Steam deployment or D2-03 instance recovery changes.
