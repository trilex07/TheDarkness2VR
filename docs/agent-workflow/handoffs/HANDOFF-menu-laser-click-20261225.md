# Handoff: Menu trigger acts on the item under the laser

**Date**: 2026-12-25
**Task ID**: menu-laser-click-20261225
**Role**: SIDE
**Branch**: claude/left-handed-1225
**Baseline**: 903aba67
**Integration commit**: pending

## Goal
The trigger must never confirm "delete the campaign" while the laser is on Cancel.

## Status
Ready for Review. Host-tested and tried in the real game with the OpenXR simulator. No headset run.

## Cause
The menu trigger was sent as pad A. The game applies A to its gamepad focus, and in its question
window (`Confirm.swf`) A is OK wherever the laser points. OK and Cancel there are gamepad hints:
a real mouse click on them does nothing either.

## Change
- Menus: the trigger is a left mouse click at the laser point. The game reads the button mask
  (movie+F0) right after the cursor getter that this mod already owns, so the bit is set there, on
  the native window thread, only for the movie making that call. The real mouse button is kept.
- `Confirm.swf`: laser on OK = A, on Cancel = B, beside both = nothing. The choice is fixed when the
  trigger is pulled. Positions are measured; they were the same for one to three text lines.
- The talent tree keeps pad A, its click route is not tested.
- Stick navigation and a refused cursor hook keep pad A as before.
- `[Input] MenuLaserClick=1` (default). 0 = pad A in menus; the question window stays protected.
- build.ps1: machine path removed, a missing frame generation library prints a warning.

## Evidence
- native_flash_cursor: 51252 checks with the original game bodies (press, hold, short tap, ray leaving,
  stale press, covered menu, real mouse button). controller_menu_pointer: 359. Menu polish 35,
  VR settings and handedness suites pass. Both build variants compile.
- Simulator, SHA-256 a37209d8 (before the talent tree exception, the only later code change):
  New Game question: beside and between the hints it stays open, Cancel closes it. Exit question:
  Cancel closes it. One-button notice: OK closes it. Main menu, Options, Continue, Pause, Relics and
  Resume open by click. Pause > Main menu: Cancel returns to Pause, OK leaves. After Resume the
  trigger is no menu button. Toggles and arrows in Game Settings react once per pull (earlier build
  of the same click code).
- Volume sliders do not react to a click on the bar. Dragging the handle and the stick were not tried.

## Next Steps
1. Headset check of the question window and the menus.
2. Talent tree: try the click there, then drop the exception.
