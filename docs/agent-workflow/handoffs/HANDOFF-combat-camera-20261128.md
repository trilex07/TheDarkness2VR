# Combat camera and controller feedback

MAIN, 2026-11-28. Worktree `C:/Users/Trilex/Darkness2VR-simulator-integration-20261128`,
branch `codex/darkness2-simulator-integration-20261128`. Source `b67e6366`.

The source camera's exact selected player owner was missed by the scanner
in private PID 29436. Its vtable was at `199CF9F0`, with only `0x610` bytes
left in the first committed region. The confirmed owner type, controller
back-reference, selected avatar and native matrix all matched. The remaining
fields were in the adjacent readable region. Searching for the vtable now
bounds the pointer read within its region and fault-checks the known
candidate fields individually. The original selected avatar check, native
dispatch, source-state restoration and alternate view/ladder bypasses
remain in use.

Native fire serials now preserve their grip pulse if the trigger is already
released or reload has begun. Normal adaptive trigger release keeps its
existing short window. Taking damage emits a finite pulse on both OpenXR
controllers. The source is the selected avatar's health, pinned by the
seven-byte getter at `9120D0` and native vtable slot `+14C`. A retained impact
transform can remain high after composition is disabled. Environment
feedback uses its own live signals. The protected build defaults to the
native no-shake and event paths. Explicit configuration values still apply.

## Evidence

- The native x86 fixture exercised 10,000 dispatches, stack and reference
  ownership, restoration, alternate camera and ladder gates. The actual
  scanner found a candidate across two readable regions and refused one
  whose fields crossed an inaccessible area. The exact executable audit
  passed with 155 relocations. The camera event and actual haptic body
  fixtures passed 38 and 32 checks.
- Private run `chapter-private-combat-camera` used the integrated candidate
  SHA-256 `BACD1D7E3E04658B3699D6459E4BEB9423642238AE0085225114F706AC32A18C`.
  Its selected camera source published and dispatched. Matched captures
  recorded an accepted OpenXR pulse on the left or right for that hand's
  actual shot, and accepted bilateral pulses on native health loss from 200
  to 155.
- At rest, each hand's separate shot interval collected 314 camera samples.
  Position and all three rotation basis vectors remained exact throughout
  both intervals. In a 2,727-sample damage interval the three axes stayed
  exact. The character body and camera each translated 0.882076 game units
  from before an identified hit to the settled position. The camera's
  position relative to the body was identical at both endpoints.
- Timelines and native receipts are under
  `captures/simulator-20261128/chapter-private-combat-camera` in the
  simulator-fixes worktree. The collision case exited normally and released
  the shared lab. Steam and user saves were preserved.
- The simulator validates and accepts OpenXR vibration calls. Physical
  controller vibration was outside this runtime check.

### Key evidence SHA-256

- `combat-camera-witness.log`
  `19E9180592F6F03F44D048B6CA6FD77991766BCFD6E2BDC8B764DB7B5B78F5E5`
- `fixed-clean-left-camera-timeline.json`
  `9EEEA7B600725C3841ED02717C35A61F89020972F2A0CFB8CE56B150EE8917D6`
- `fixed-clean-right-camera-timeline.json`
  `AA85038F50E57BCE4792D5780DE35EBEEDACC66E90CA6FE42663C0E8ADA5C39A`
- `fixed-axes-damage-camera-timeline.json`
  `3D224E62D081724453F8B0FE55708A23F0D7A0FF1B536AE0E9AEDD801E7C8582`

## Integrated release build recheck

Source `26942d91`, x86 release build
`build/combat-final-20261128/d3d9.dll`. SHA-256
`55BB00D09AD16D11752DF0178A17B10330FDF5135C9B03C3E9BCB4199106C833`.
The exact DLL ran on the private crane checkpoint without a recovery
fixture in `chapter-private-combat-final`, PID 3352. The simulator accepted
the charged right-hand shot at 80 ms and both 100 ms health-loss pulses.
The isolated right shot collected 315 samples at one position with one
rotation basis. The left interval overlapped native damage from 200 to
155 and maintained one rotation basis. The earlier separated left shot
and body displacement measurements cover those events independently.

The same build selected the measured stroke for a no-target cylinder and
applied native speed 100 with velocity (84.630, 29.365, -44.447).
A follow-up grip during the hostile wave did not attach a prop. This run
closed normally, restored private lab files and released the lease.

- `combat-final-witness.log`
  `BC35D5425302791A9164A2691CA08533D3F5010B18D1A77EEF5FB3260956252E`
- `final-right-camera-timeline.json`
  `5D95D0CE7B7E45CA3E2DCDA1B47C59469BA4B334E9338521B08B167698481606`
- `final-left-camera-timeline.json`
  `8773AF99EB1BB8DD5793DB48CB66BB29FADF55E2581A2BE0D4CA70405F64C889`
- `final-free-stroke-stroke.json`
  `93E5E127F41FC06E153E884700CB6A028AFDD801A01C49C1AAA0024B11235E22`
