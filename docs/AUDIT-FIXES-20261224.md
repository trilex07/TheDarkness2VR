## 2027-01-02 | Core 0.40.0 | Controller labels

src/d3d9.cpp reads optional system properties and interaction profiles for
labels only. D2-01 KeepsSubmittedLayers and stereo cleanup remain intact.
D2-03 instance loss and D2-04 build fallback remain open. No session recovery
or build policy change. Both offline x86 variants linked pinned TXFG.

## 2027-01-02 | OpenXR stereo setup and startup reporting

Core 0.36.0 added named errors for runtime discovery, D3D11 and tracking space in src/d3d9.cpp.
EnsureSwapchains now validates both enumeration calls, counts and textures.
A partial pair is discarded before retry. The x86 offline test covers 13 faults.
The null right-eye fixture was incorrectly accepted at bb2531d. It now fails cleanly.
D2-01 KeepsSubmittedLayers remains in place. Session loss after a successful
start remains separate. No Steam deployment or physical acceptance.

## 2027-01-02 | Core 0.28.0 | OpenXR startup

Use the registered 32-bit Virtual Desktop Streamer runtime if the known
default is idle and no running compositor takes priority. Preserve an
external XR_RUNTIME_JSON. Log only the alternate manifest filename.
The x86 loader test passed with a delayed fake headset. Recovery after
instance loss remains separate. Headset and in-game validation pending.

# Audit fixes and open problems, 2026-12-24

Source audit of `codex/steam-fg-dlaa-1212` at `3ad05db9f`. Line numbers refer to that commit; the quoted line is the anchor once they move.
Found by reading the code. No MSVC build, game launch or headset run was done.

## Before you edit or merge

1. Search this file for the files you change.
2. READY: the fix is a commit on `audit/open-fixes-20261224`. Merge that branch or cherry-pick the commit, then run the check shown in the item.
3. ELSEWHERE: the fix exists on another branch and has to be ported.
4. OPEN: not fixed. If your change touches this place, fix it or say in the handoff why not. Do not rewrite the line unaware of it.
5. HYPOTHESIS: confirm the problem before changing code.
6. After the work, set the status to DONE with the commit hash, in the same commit. Never delete a row.

The rules in the project guide still apply: one behavioural change per build, dedicated branch, no higher evidence level than was run.

## Overview

| ID | Priority | Status | Problem |
|---|---|---|---|
| D2-01 | P1 | DONE | A repeated frame overwrote the kept layers with an empty projection |
| D2-02 | P1 | DONE | Frame generation stayed off after STOPPING then READY |
| D2-03 | P1 | OPEN | Instance loss only stops helper modules; VR is not recreated |
| D2-04 | P2 | OPEN | build.ps1 succeeds without TXRFG and has a machine-specific fallback path |
| D2-05 | P2 | HYPOTHESIS | The ring writer takes the first free slot and may overwrite one the GPU still reads |
| D2-06 | P2 | OPEN | The TXRFG path waits up to 5 ms per eye although the header promises timeout 0 |
| D2-07 | P2 | OPEN | Synchronous capture spins on the CPU for up to 2000 ms |
| D2-08 | P3 | HYPOTHESIS | cppcheck reports possibly uninitialized values |

P1: the player loses VR or a feature until a restart. P2: stutter, possible crash or silent degradation. P3: upkeep.

## Items

### D2-01: A repeated frame overwrote the kept layers with an empty projection

Gaze review 2027-01-01. The OpenXR input changes leave this path and its audit status unchanged.

P1, DONE in 1140a905. MSVC x86 build with -DiagnosticCapture and the presenter test pass.

```text
src/d3d9.cpp:7769  if (XR_SUCCEEDED(endR) && layerCount > 0) {
```

- Change: Included, see handoff decoupled-last-layers-20261224.
- Done when: MSVC x86 build and the offline tests.
- Check that the fix is present: `git grep -n "KeepsSubmittedLayers" -- src/d3d9.cpp`

### D2-02: Frame generation stayed off after STOPPING then READY

P1, DONE in e89e7e5b. MSVC x86, pinned TXRFG: the restart case fails on the old header and passes on this one.

```text
src/txfg_xr_runtime.h:400  void Close() noexcept {
```

- Change: Included, see handoff txfg-session-restart-20261224.
- Done when: Rerun test_txfg_d3d11_bridge against the pinned TXRFG (Win32 /MD).
- Check that the fix is present: `git grep -n "keep the Configure binding" -- src/txfg_xr_runtime.h`

### D2-03: Instance loss only stops helper modules; VR is not recreated

Gaze review 2027-01-01. The OpenXR input changes leave this path and its audit status unchanged.

P1, OPEN

```text
src/d3d9.cpp:6285  } else if(ev.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
```

- Change: On EXITING, LOSS_PENDING or INSTANCE_LOSS_PENDING: stop the presenter, release swapchains, spaces, session and, for instance loss, the instance. Then retry creation with a growing delay. Clear the permanent-failure flag only after a successful restart. EXITING requested by the mod itself must not restart.
- Done when: Simulator: end the session from the runtime side, start it again, and stereo returns without restarting the game. Normal shutdown still exits cleanly.

### D2-04: build.ps1 succeeds without TXRFG and has a machine-specific fallback path

P2, PARTLY DONE

```text
build.ps1:38  (machine path)
build.ps1:48  if (Test-Path $txfgLib) {
```

- Change: Fail when txfg.lib is missing, unless an explicit switch is given. The machine fallback path was removed on 2026-12-25 and a missing library now prints a warning.
- Done when: A build without the library exits with an error.

### D2-05: The ring writer takes the first free slot and may overwrite one the GPU still reads

P2, HYPOTHESIS

```text
src/xr_decoupled_presenter.h:36  if (s.reading) continue;
src/xr_decoupled_presenter.h:364  void FinishReadingSlot(int idx) noexcept {
```

- Change: Prefer the oldest free slot and free a slot only after a fence or query confirms the copy.
- Done when: A ring test covers a slot released while its copy is pending.

### D2-06: The TXRFG path waits up to 5 ms per eye although the header promises timeout 0

P2, OPEN

```text
src/txfg_xr_runtime.h:8  //   - Zero blocking GPU synchronization (xrWaitSwapchainImage timeout=0, no CPU readbacks, no pipeline sta...
src/txfg_xr_runtime.h:257  wait.timeout = 5'000'000;
```

- Change: Choose one: a zero timeout that skips the slot, or a corrected comment plus a combined limit for both eyes.
- Done when: The worst-case wait per slot is bounded and documented.

### D2-07: Synchronous capture spins on the CPU for up to 2000 ms

P2, OPEN

```text
src/shared_capture.inl:237  const ULONGLONG start = GetTickCount64();
```

- Change: Use the existing src/gpu_query_pause.h in this loop.
- Done when: CPU time of the wait drops with no change in captured frames.

### D2-08: cppcheck reports possibly uninitialized values

P3, HYPOTHESIS

```text
src/stereo_replay.inl:166  for (int i = 0; i < ntags; ++i) if (tags[i].key == key) { tags[i].tag = t; return; }
src/stereo_replay.inl:180  if (chains[i].key == key) { chains[i].base = base; chains[i].stage = stage; return; }
```

- Change: Confirm first; initialize only if a path really reads them.
- Done when: cppcheck is clean, or the false positive is recorded.
