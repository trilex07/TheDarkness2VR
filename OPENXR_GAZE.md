# OpenXR gaze integration

Branch `codex/gaze-0101-darkness2` builds on `05a735f`. The entry point is `src/tx_eye.h`.
The session uses its existing action set. Bind before the one attachment. The runtime
owns child spaces and the tracker through session destruction. The renderer reads a
short-lived in-memory snapshot. No gaze recording is required.

* Steam Frame and compatible Pimax runtimes use `XR_EXT_eye_gaze_interaction`.
* Meta Quest Pro can also supply `XR_FB_eye_tracking_social`. It must be exposed to
  the PC app and permitted by the runtime. This signal can be smoothed. A valid pair
  of eyes is combined after quaternion sign alignment. EXT has priority.
* An existing PSVR2 Toolkit reader, where implemented, remains a fallback. The OpenXR
  ray already uses +X right, +Y up, -Z forward. Never apply the Toolkit axis flips to it.
* A reported extension or headset name does not prove a live signal. A tracked pose
  is required. An unrecognized system name with valid data is displayed as OpenXR.
  The availability line is separate from the renderer's blink hold and user settings.
* Keep the headset's own fit, IPD and calibration. No headset-specific angular offset
  has been measured. Test the centre, all four edges, a blink, tracking loss and
  reacquisition, with the head stationary and then turned. Check that the selected
  detail region or interaction follows the eyes. Retest with permission denied.

The x86 and x64 host fixture passed simulated EXT and FB dispatch, binding, invalid
orientation, stale samples, driver fallback and device labels. No physical headset
or in-game acceptance is claimed.
