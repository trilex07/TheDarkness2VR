# Native menu receiver and controller fallback, December 4, 2026

## Functional confirmation

The released build heard the trigger and could open the mod's VR Settings,
but the stock movie did not activate an aligned row. The legacy cursor also
requested coordinates beyond the Windows client extent.

The candidate applies the submitted viewport ray at the admitted game's
native mouse getter. It reuses the verified Steam COM route when available.
The isolated runtime used the native window's retained mouse reference
instead. The receiver graph is checked again while that reference is held.
The original Flash transform and button delivery are preserved.

- Native Main > Options > Controls worked via laser with the retained
  receiver in simulator run `simulator-20261204-menu-flash-test`.
  The run used candidate SHA-256
  `2ABC8D49A29D219B20294BD3FA833BC8882048598E845944DF7313097BFBFC35`.
- In `simulator-20261204-menu-pad-fallback`, movement on the left stick
  returned control to the stock menu. Left stick and A opened Options and
  Controls. B returned to Main. The same run opened VR Settings via the
  trigger with the legacy cursor selected.
- In `simulator-20261204-menu-pause-confirm`, the menu trigger route also
  received input with Jackie gesture controls unavailable. The controller
  opened Options from Pause, opened Game Settings and enabled subtitles.
  The projected Pause beam can still differ from the highlighted row in the
  simulator's per-eye composition. Treat the physical stereo beam alignment
  as pending. The run used candidate SHA-256
  `C6C3B37F6BA965A03D5CD21C739FA153937CF57AF90EEA36A880A1F7529BF094`.
- The Flash CPU fixture passed 51,220 checks, including 51,005 comparisons
  against the native coordinate transform.

The source default is now `[Input] NativeFlashRayCursor=1`. Existing profiles
with explicit `0` retain the legacy cursor and gain the stick fallback. Use
`1` to validate the native receiver on a player profile.

## Other feedback

- Both tentacle stroke routes now project the right-hand movement into the
  current head frame. The older bridge previously used the initial
  calibration yaw. The exact transform passed 16 vectors at yaw 0°, 90°,
  180° and pitch 90°. The running game logged the protected stock RB/stick
  path at all three yaw angles. Native hitbox behavior in an enemy scene is
  pending.
- Three simultaneous-eye subtitle samples in the Streets prologue showed
  one aligned text line at the centre pose and at ±0.14 m of lateral head
  movement. In the crane scene, switching `AimIndicator` from `1` to `2`
  saved the setting and produced a visible dot in both eye images at the
  same three poses. Each raw eye image uses a different compositor FOV, so
  pixel positions alone do not verify physical fusion. The player's scene
  and whether the report refers to the native reticle or VR dot are open.
- The protected throw fixture passed 1,314 checks and the native throw
  comparison passed 2,000 calls. The crane scene's propane cylinder used
  `NativeThrow route=stroke`, with native speed `100.000` and no accepted
  target. Repeatability and the accepted-target route still need comparison
  on the same checkpoint and prop.
- Darkling Execute needs the player's level/checkpoint, button prompt,
  physical button and a keyboard comparison at the same prompt.

The crane run used candidate SHA-256
`2939D7919BF819A85A778CA17DBFECDBF9699306E6B824DD8B3AEA707E1856DB`.
Evidence is in `simulator-20261204-gameplay-feedback`, including
`gameplay-witness.log`, `melee-stroke-receipts.json`, `aim-dot-eyes-{0,1,2}.jpg`
and `cleanup-verified.json`.

## BrothelMain follow-up

- The front-end keeps compositor quad hit testing and rendering. With
  SubmitMode 4 gameplay menus, the pointer tip uses the same normalized Flash
  hit and orthographic scaling as the menu pixels. The beam is drawn into the
  acquired eye image before release. The pointer UV does not depend on the
  runtime's separate quad projection.
- The first diagnostic returned `E_INVALIDARG` for default RTV creation.
  The runtime allocated `B8G8R8A8_TYPELESS` (90) for an sRGB swapchain (91).
  Selecting an explicit sRGB RTV allowed both eyes to draw. The candidate
  `28D75A37CF92A10A98A9ADE7B4E2514E2384B901A66EEFCC2DC74655FBAFE024`
  uses the fixed view and defers native receiver installation until the
  game window itself owns foreground. The latter avoids spending the only
  attempt on a same-process startup window.
- Simulator `pause-ray-typed-view` showed the tip on Options, Resume and
  Relics in both eyes. Trigger opened the native Options movie (`flags=4`).
  Options tip `(719.2,797.3)` matched across both submitted 1280 × 1400 eye
  images. The 1,600 × 856 preview places the tips around `(449,487)` and
  `(1249,487)`, on the highlighted labels. Physical headset acceptance is
  pending.
- `BROTHELMAIN.LEVEL` in the private Level Choose fixture loads Strong Silent
  Type. The direct transition shows Venus handing Jackie the gun. The private
  checkpoint (`23F406348F5462500ED8C6F6337725A0D2D757650B4C65B904C2B0084FA4B968`)
  resumes the first playable hallway after the cutscene. The Darkling Execute
  prompt is later, after Jackie reaches the stairs and hands off control.
- The visual test against the first two hallway opponents confirmed native
  RB/stick dispatch and a rendered strike after a head turn. The targets
  showed no confirmed hit reaction or damage from those strikes. Use the same
  checkpoint for a stationary enemy with a matched baseline and inspect the
  native melee targeting path separately from gesture direction.
