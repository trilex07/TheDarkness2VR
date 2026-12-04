# Darkness II VR player feedback, December 4, 2026

The released installer build is `e704a3b6`, DLL SHA-256
`9D0A121C1E1EECA4C7C8FD9BDEF47DCB284BD96D4054A323FFC5BA1F53159DE3`.
The reporting setups are Quest Pro (dava6711) and Steam Frame with the latest
SteamVR beta branch at report time (drinksalottatea).

## Standard menu pointer

Reproduced on the released DLL with the process-local simulator, private
save, and `NativeFlashRayCursor=0`. Right-trigger presses while pointing
at Options and at Controls inside Options left the stock screen open.
Keyboard arrows plus Enter opened Options. The same simulated right
trigger successfully opened the mod's VR Settings panel. See the stereo
captures `native-options-raw-after.jpg`, `native-controls-trigger-after.jpg`,
and `vr-settings-trigger-after.jpg` under `simulator-20261204-menu`.

The source logs a verified native menu frame and recognizes the trigger as
menu input. The legacy cursor maps to the eye cache, and at UV
`(0.595,0.871)` it requested `(761,1219)` while the cursor stopped at
`(761,1071)`. The laser geometry can keep tracking even when native Flash
does not select the row. The clamp observation alone does not explain
every failed click. The failure on Options was also visible at an in-range
cursor sample. Validate hover and confirm at the Flash consumer.

On the same DLL with `NativeFlashRayCursor=1`, the experimental hook
logged an admission refusal. Its stock pad fallback let the left stick and
A open Options, then Controls. See `pad-options-settled.jpg` and
`pad-controls-settled.jpg` under `simulator-20261204-menu-native-flash`.
That run confirms pad fallback on the simulator, with the pointer hook
refused. Quest Pro and Steam Frame behavior on that setting is unverified.

## Open checks

- **P0, Darkling Execute.** Get the level/checkpoint, the exact on-screen
  button prompt and the control pressed. Compare accepted keyboard input
  with raw OpenXR and delivered XInput in that scene. Existing Jackie and
  action-movie ownership can preserve stock inputs, but which path
  consumes the player's press is unknown.
- **P1, native menu.** Fix the native hover and confirm path with visible
  evidence for stock Main, Options, Controls and Pause. Include controller
  stick, confirm/back and the VR Settings entry in regression coverage.
- **P1, stereo UI.** Capture both eyes at the same instant for subtitles
  and the aim dot. Reproduce each separately with lateral head movement.
  Check whether each moves with the intended UI plane or world position.
- **P1, melee.** Compare hit direction and rendered tentacle on a fixed
  target after 0°, 90° and 180° head turns from initial calibration.
  Include a native gamepad melee control to isolate hit routing from
  gesture recognition.
- **P2, throw consistency.** The current build already changes free throws
  and preserves the native trajectory for accepted targets. Compare
  repeated throws with the same prop and pose, with and without a target.
  Keep the optional left-controller chord as a separate case.

The giant flashlight remark is general difficulty feedback. It did not
include a reproducible failure.
