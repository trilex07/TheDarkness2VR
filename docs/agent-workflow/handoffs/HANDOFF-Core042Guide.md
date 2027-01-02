# Controls and aiming hints

Date 2027-01-02. Task Core042Guide. SIDE. Agent Codex.
Branch codex/core-pilot-0101, current worktree. Parent fcd9b08.
Accepted historical Steam baseline e641c9a5 per BASELINE.md, separate from this candidate.
Bootstrap, baseline, failure index and audit checked. Ready for review.

## Change

The VR Settings Controls page reads the current physical controller family per hand.
The Sony system hint resolves Touch aliases without requiring eye tracking.
The grip and stick positions follow independent role settings. The throw hint
explains the configured source and fallback, including inactive shortcut profiles.
No action binding, throw physics, hook, INI or runtime selection changes.

## Reproduction

Run test/build_vr_settings.ps1 -OutputDir <scratch> on Win32 and the existing
tests/test_swapchain_setup.py in an x86 developer shell. Ten suites passed,
including 75048 renderer checks and 276 preferences checks. The stereo fixture
passed 13 faults.
Built both x86 variants offline in isolated output directories using build.ps1
flags, pinned TXFG and the private vest include. For installer testing the
protected DLL is required. SHA-256
7c235a4c4ca525babb483a2a539d061255ef6d455b67eb16cfa415d8b9a25d7d.
Standard DLL cc13d7c3bff615b708788c3f2cb2b0f940ece1a6621f130d2c8c51f592370bdb.
Logs under gaze-0101/logs/core042*. No deployment, game run or headset acceptance.

## Remaining checks

Verify Sense through SteamVR, Index and Quest in both hand layouts. Compare
tap and button throws with valid and missing gaze in gameplay. Session loss
and build fallback remain separate audit items. No offset work required.
