# Precise tentacle controls | 2027-01-01
Branch codex/d2-precise-grip-0101. Base 496af52, matching the local 1.1.9
build folder. See HANDOFF-wrecking-aim-0101.md for the baseline experiment.

## Changes
The protected tap release uses live controller aim unless gaze is valid,
enabled for both actions and the controller guide is off. Explicit GazeThrow=0
still disables eye-directed throws. ThrowHeadAim remains a swing option.
No new target snapping, speed or gravity changes. The guide marks a direction,
not the predicted impact point.

DeferredGripRetry now defaults on. An explicit 0 keeps the old behavior.
With TentacleTapThrow=1 a second grip on Empty can end before the original
650 ms acquisition grace expires. One retry uses the current aim when the
grace expires. Keep aiming until the game reacts. Conflicts, invalid samples,
a changed owner and late Busy cancel the retry. With tap off the retry
requires the second grip to remain down.

## Reproduction
Use an external TEMP, x86 MSVC and the local Steam executable.
Run test/build_protected_left_aim.ps1, test/build_protected_left_throw.ps1
and test/build_vr_settings.ps1. PASS 450 aim, 5185 throw and 21 native
instruction contracts. Settings suite passed. Rebuilt renderer test with
tap on/off, both languages, handedness and stick swaps (5743 checks PASS).
The 20 ms trace asserts LB at 680 through 780 ms and neutral at 820 ms.
At 800 ms the 120 ms pulse ends within floating-point rounding error.

Build with ./build.ps1 -DiagnosticCapture, the private vest include from the
1.1.9 build environment and TXFG_WIN32_DIR pointing to
D:/projekty/bhaptics-1226/singularity/third_party/txrfg.
tools/assert-candidate-profile.ps1 PASS with the two 1.1.9 INIs.
x86 protected-native, all 10 exports match 1.1.9.
Candidate d3d9.dll SHA-256
0FFCAC14CA452D31FA8215CB6883DE956B22590CFFC7B39BC0E35655E3B54441

## Headset check
For a local 1.1.9 test, back up d3d9.dll, replace only that DLL with the
candidate while the game is closed and retain the existing profiles.
Restore the original DLL to roll back. In Controls enable the tentacle guide.
Aim at a canister, tap grip, then aim at the target with the same hand and
tap again without swinging. Repeat while looking away. After a miss, tap
again within 650 ms and check for one retry. Check gaze with the guide off.
No Steam deployment, simulator run, mission or physical headset result.
