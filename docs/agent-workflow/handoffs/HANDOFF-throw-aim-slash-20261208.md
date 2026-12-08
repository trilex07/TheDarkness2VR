# Handoff: throw follows aim, slash offset diagnostic (2026-12-08)

Owner L4 report 2026-12-08: (1) right tentacle slash lands slightly to the side of
where they look; (2) thrown props stick to the nearest enemy instead of the aim.

## Evidence from the owner's run (AppData\Local\Darkness2VR\d3d9.log, DLL 728c97df)
- 54 throw requests: 25 `armed=0` (token never armed -> stock camera throw with
  stock auto-aim, which snaps to enemies), 17 `APPLIED route=stroke` (free throw
  along the hand swing, mostly downward, e.g. y=-85 of speed 100), 12 armed but
  not applied. Our 12-degree target selector reported `nativeTarget=0` every time.
  So the "sticks to enemy" is the stock auto-aim on unarmed releases, and "not where
  I want" is the stroke route.
- Slash: protected path sends stock RB + right stick in the head plane. The stock
  attack strikes along the game camera, which stays at the recenter reference while
  the head turns (HeadLookMode=0, HeadGeometry=1). Hypothesis: offset = head yaw vs
  game camera. Not yet measured.

## Change (source in D:/projekty/darkness2-dlaa-txrfg, uncommitted)
- `[Input] ThrowStrokeFallback` (default 0): untargeted armed throws follow the aim
  ray (gaze/controller), not the swing.
- `[Input] ThrowTargetConeDeg` (default 5, 0..12, 0 = no snap): native target query
  cone; selection also rejected unless the best sorted candidate is inside the cone
  (drops script-forced / out-of-cone picks).
- `[NativeThrow] unarmed:` log line records which gate refused arming (for the 25
  unsteered throws).
- `[ProtectedGesture] ... head vs game-camera yaw/pitch` log line at each slash.
- test/protected_left_throw_test.cpp: fixture globals + out-of-cone case.

## Verification
- L1: build.ps1 -DiagnosticCapture OK; test/build_protected_left_throw.ps1 PASS
  1322 checks.
- L2: not run (no simulator throw/slash scene this session).
- Installed for L4: d3d9.dll SHA256 CAA8A15DB6242D41BDFD190C327465BCF3BFC9D01C6399EE0B093395750A0012.
  Rollback: copy `d3d9.dll.bak-20261208-before-throwaim` (728C97DF...) over d3d9.dll.

## Next
- Owner L4: throw at a wall next to an enemy, and at an enemy directly; slash with
  head turned left/right. Then read the log (game closed): `unarmed:` gates and slash yaw.
- If slash yaw matches the miss, fix by aiming the slash along the head (needs the
  slash hit query found; the protected camera getter already serves CB0040 queries).
- Unarmed throws still use stock auto-aim; fix depends on the `unarmed:` gate data.

## Owner L4 result (2026-12-08 22:10, DLL CAA8A15D)
- Owner: "throwing much better now". Log: route=configured (aim) x2, route=target x1
  (enemy at 1.6 deg inside the 5 deg cone), 4 unarmed.
- All 4 unarmed: grabFire set, grabEntity=0 at release -> nothing held by the time
  the throw fired (probably an empty LB / already-dropped prop), so stock handled it.
- Slash: 10 strokes. Head vs game-camera yaw mostly within +-2 deg, pitch steady
  +5 deg; but -15, -79 and +31 deg when the head was turned. A slash is a miss
  whenever the head is turned away from the body camera. A steady +5 deg pitch is
  also present.
