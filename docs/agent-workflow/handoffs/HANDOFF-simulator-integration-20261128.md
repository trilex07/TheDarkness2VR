# Handoff: Simulator integration for ladder, fog, and grab

**Date**: 2026-11-28
**Task ID**: simulator-integration-20261128
**Role**: MAIN
**Branch**: codex/darkness2-simulator-integration-20261128
**Worktree**: C:/Users/Trilex/Darkness2VR-simulator-integration-20261128
**Candidate base**: 1f8f198b with the ladder dismount applied at c98da8d5
**Integration commit**: pending acceptance

## Active grab

The existing protected camera getter served the inventory ray. The prop
grab request reached native acquisition through an independent call chain.
The stock-aligned control reached the acceptance function at 00909310 from
00CE9CC5 with a 00FE1CF8 cylinder and then attached it. The off-axis control
under the same observer did not reach acceptance. This was a selection
failure upstream of the threshold at 009096E0.

Hardware observation of the selected actor's fire object identified the live
query entry at CE9A5C and its parent C0BEE6. The stock code also calls this
entry from CC86DA. The two paths prepare transforms through 64FD90 and BF2750
before the native selection routine CB0040. The protected bridge now supplies
the tracked ray for those exact native call chains. The existing body
camera, visibility tests, native candidate references, range and grab
physics remain under the game. Throw selection still uses its own scope.
The independently executed x86 prologues established the CB0040 frame and
the caller return at frame +48. Stack-proof SHA-256
`91E838CEBED60EE731FED3B3E5D1D2296E446FB32EDC148319AB9464685ACEDF`.

## Evidence

- Diagnostic build SHA-256
  `ED1680758B6CC2D74F49B09C5C60955D1518D70815BE0626E3CB848832712BBB`.
  x86 ABI fixture passed 151,040 checks, including the active and unrelated
  caller frames. All 11 protected-profile and 50 capture validator tests passed.
- Private run `chapter-private-map-grab-retest`, PID 22156, loaded the copied
  crane checkpoint without using the Steam save. On the left cylinder trial
  Jackie's stock position and forward stayed unchanged, while the tracked
  direction was (-0.28030, 0.54145, 0.79263), 106.3 degrees from stock forward.
  Native acquisition reached 00909310 with candidate `3C98D770/00FE1CF8`.
  A separate read-only owner trace observed that exact reference in +558
  and then +580 about 102 ms later.
- `v2-cylinder-native-attachment.json` SHA-256
  `151997E75652052824F3D875195DF56CDB2069FE1B2FDBFD8858F839FAEBB791`.
  `v2-cylinder-crane-native-acquisition.log` SHA-256
  `1A9895AEDA0989CFA259FFE960E04FAC6711520CF1975FB9C087C7715EDD0B2C`.
  `v2-cylinder-settled.jpg` SHA-256
  `81457E44C0B15D5E0C217E11DD1BD3171925DEEFB1BA7B7F4D8D463674BC6A35`.
  The native observer used the inactive slot on the selected game thread
  and detached with zero register restoration failures.
- Ladder, Villa height fog and a contributing Villa shadow passed in
  separate private runs. See the ladder and Villa handoffs for the exact
  captures. Physical headset acceptance remains open.

## Throw selection and stroke fallback

The protected release now retains two directions from the same valid request.
Gaze or controller aim feeds native target selection, and the measured hand
stroke feeds the free throw. A successful native target trajectory keeps
its calculated velocity and spin. The existing optional solver-failure
elevation setting remains available for that specific failure path.

The private `chapter-private-throw-routing` run used candidate SHA-256
`6A469FAA13F65EDD59DFC1EFB6302389C1D67CB3B39EE232FEECE2AD98C4F864`.
The simulator independently aimed and moved the left controller with a
49.44-degree separation. The first cylinder had no admitted target.
The log reported `route=stroke`, native speed 100.000, and velocity
(84.393, 30.492, -44.137), matching the measured stroke in the native
world basis. The stereo capture shows the impact flash near the crane cab.
The grapple released its held reference. The subsequent encounter killed
the private avatar before the next cylinder could be used on a hostile.
The live hostile trajectory result is still pending.

- `free-stroke-held-stroke.json` SHA-256
  `29A26DD3D78610EF998C8EEB2AA18929B5A07F54E059649EB02982BC1A5E43A7`.
- `free-stroke-impact.jpg` SHA-256
  `31759F28282C3358E5BE1ADD8ECE3B691D3FF85A0A6A243D68525A7AE8F076E8`.
- Protected release fixture passed 1,242 checks. This includes closest-angle
  ordering, target solver preservation, no-target stroke, absent selector
  stroke, speed and W preservation, and existing owner/input gates.

### Native target result

`c3a4db2a` fixes a second reference layer at the selector's return. The native
filter takes a retained reference directly. The selector returns the address
of a result slot containing a retained reference. Its NPC check previously
received the slot. The exact consumer at `878B3A` passes that slot to
`84BBA0`. The callee reads the reference and increments its count. The
selector at `CB17B1` and `CB17B8` stores the same reference from the
candidate record in the slot. The existing fixture now models both result
layers and a native empty reference. It failed at the object identity check
before the fix. The corrected fixture passes 1,242 checks. The full native
selector audit passes 28 contracts and all 124 relocated calls.

Integrated x86 build SHA-256
`64E064E8A789B318BF26E95C77EF91DFFD3BDD723B0754C1775317214748E62D`.
An owned private trial used the same fix with the private avatar recovery
fixture and candidate tracing enabled. One no-target cylinder again went
along the stroke at speed 100. The engine admitted a live NPC roughly
4.2 degrees from the aim into its ordered list on one throw, then
returned an empty reference. The reason for that refusal remains open.
This trial establishes the scope reached the real encounter and preserves
the stroke when the game refuses a candidate.

- `chapter-private-throw-target-result/throw-target-trial.log`
  SHA-256 `6CBF30DECD579F354F545BF4DC8C8CE723A0EABA5AD4B672EAAC5EF7541E88DD`.
- `chapter-private-throw-target-result/result-exposed-target-stroke.json`
  SHA-256 `00B8DEDE53B051A4E3DF9038729A2386F23B2B57BFDB64594CA0978A873087BF`.
- `chapter-private-throw-target-result/result-second-cylinder-enemy.jpg`
  SHA-256 `8986C3B3E0B5ACD38A51CF3FB4AB10A5BF13D2ACC213E67476A072A3CBD9039D`.

Combined grab/fog/ladder build `ED168075` loaded the copied warehouse alley
and reached the chain-link barrier at (116.957, -3.250, -20.500). That route
did not reach the ladder. The separate proven ladder run still applies to
the exact same ladder implementation.

### Integrated hostile retry

The release DLL `55BB00D09AD16D11752DF0178A17B10330FDF5135C9B03C3E9BCB4199106C833`
was exercised in the private `chapter-private-throw-proof` case, PID 41004,
from the same copied crane checkpoint. Rotating the simulated headset
changes the screen pixel for a fixed world stroke. The trial projected the
earlier successful crane stroke back into the current view and reproduced
the fallback with velocity (84.686, 28.518, -44.889) at speed 100. The
hostile wave spawned. Once the wrecking ball broke the middle pillar,
a rebar attached and an armed release aimed at the yellow opponent beside
the barrier. The query returned no NPC. The rebar used its measured
stroke at speed 70. A follow-up flanking pass showed the opponent's
exposed side, but the attempted re-grab did not attach and the avatar
reached one health point. The positive target path in a live encounter
is still pending. The test case exited normally and released its lease.

- `throw-proof-witness.log`
  `AE08ABE524BFB5D5382F995F83F9001F89C0D02E9FDC5EC83094E21AA17C7AFA`
- `proof-broken-pillar-targeted-stroke.json`
  `BEC0104BC38A27A717D8E670B793CE7128C661B04F7497AA518EF11C133C5DE4`
- `proof-broken-pillar-held.jpg`
  `76FAC6A528FDD46CA4EE0400F3DCFB1CE816D149D5D23E8533909BB707F287BC`
- `proof-broken-pillar-result-live.jpg`
  `6E01E9D65051DDD27DECA2F0007C976707C3912048F2579D77F31A6C51EBE547`

### Live enemy hit on the release DLL

The diagnostic replay `chapter-private-throw-debug-repeat`, PID 28484,
first reproduced a real accepted target with the private avatar recovery
fixture. Both NPCs passed the initial native filter. The ordered first
candidate was `2CF0BFD0` at (60.760, -7.188, -18.947) and the native
visibility ray hit that exact actor. Native velocity
(56.890, -11.024, 39.268) survived release unchanged. The frame after
impact shows the targeted actor reacting beside its cover.

The exact installer candidate was then retested in
`chapter-private-throw-release`, PID 39912, with normal health and no
recovery fixture. The first cylinder reproduced the no-target stroke.
After two natural checkpoint reloads the native grab owner recorded the
rebar held, and the simulator aimed at the opponent on the near side of
the left barrier with the stroke 47.485 degrees away. Request 4 reported
`nativeTarget=1` and `route=target`. Applied velocity
(55.483, -7.533, 42.011) exactly matched the native solver at speed 70.
The stereo impact frame shows the selected opponent reacting and dropping
his weapon. The game exited normally, released the lab lease, and the
Steam files, save and global XR registration passed the restoration check.

- `release-throw-witness.log`
  `58EB2349DBC05EB70D4791DDD490D7C0AD13B9E0F9FDEA191E2EF1A40C735EE3`
- `release-third-rebar-1-target-stroke.json`
  `FE522945759866527CC0D76D033CDC236B37A6FBBEC4007F52F3CE7236A9B644`
- `release-third-rebar-1-native-attachment.json`
  `6AF233C734D6A63FD87745A02F818B26CFCF69B4A8B3C5B24363C62CEB7128AC`
- `release-third-rebar-1-held.jpg`
  `DE7852C0A4631FFA341E5C8485619FA7FD657539EBF8315F7EA65F2C077DCAFA`
- `release-third-rebar-1-impact-live.jpg`
  `FE94229A79471006F8092124811F1A52577F11A683502CCAC5A1D628F3CCDAAF`
- Diagnostic `live-target-witness.log`
  `B579A60C4DAF9426DBCC2FEBC7583980AC1999EECF9656AAAA2910CB7F3DA66E`

### Installer publication

Trilex Mod Installer 1.1.5 catalog 1.1.33 now serves this exact runtime.
The public VR core and full installer were downloaded and hash-verified.
The actual installer core upgraded a private copy using both signed
catalogs and preserved byte-identical custom settings in both Darkness II
INIs. The Steam installation retains the previous accepted binary.

[Published installer](https://github.com/trilex07/TrilexModInstaller/releases/download/installer-1.1.5/Trilex-Mod-Installer-1.1.5-Darkness2-VR-20261128-win-x64.zip)
