# Wrecking Ball | grab and throw audit, 2027-01-01

Branch codex/d2-wrecking-check-0101. Offline only. Compared 003abf7 to
54e4418 (issue 18). The protected acquisition ray and 650 ms empty-grab
grace are unchanged. The aiming and throw sources and fixtures are also
unchanged between 54e4418 and the local native vest source 496af52.
Local installer core 1.1.9-20261227 d3d9.dll SHA-256
98F0B8774CC86EB62BF576824705F700619A2F47C7D77B2D88E6C1BD5FF6AEC3
ships TentacleTapThrow=1, as does the Dec 26 core. Dec 25 omitted it.
Steam DLL 0C673A77BD265DCF61F5F5F01CCB4D86176657D9EE29EC5AEAB6E264B65B9A25
differs. Player settings and exact build unknown.

Run test/build_protected_left_aim.ps1 and test/build_protected_left_throw.ps1
with TEMP outside Git, x86 MSVC and the local Steam executable.
450 aim and 3087 throw checks passed, plus 21 character instruction
contracts. The latter do not validate propane physics.

* Empty feedback, default DeferredGripRetry=0. Grip at 20 ms emits LB.
  Repress at 220–340 ms emits nothing, press at 760 ms emits LB.
  Identical with tap enabled and disabled.
* GazeThrow=1, no eye sample, hand forward, head 90 degrees right,
  120 ms second press. Native velocity (3,4,0,.75) becomes (5,0,0,.75)
  with ThrowHeadAim=1 and (0,0,5,.75) with it off. Acquisition without
  gaze uses controller aim. Controller guide only forces acquisition.
* A tap shares the direct button flag, skipping the mod's NPC selector
  in throw_target.inl. A swing can use that selector. No evidence that
  this mission target qualifies. Avoid changing target selection blindly.

For a mission comparison record headset, handedness, INI, GazeGrab,
ProtectedLeftThrow, GazeThrow and ThrowTarget lines. Separate empty
acquisition from a held prop. Compare tap against the optional grip +
movement stick click with the controller guide enabled, on the same save.
No mission replay, headset or player log available in this audit.
