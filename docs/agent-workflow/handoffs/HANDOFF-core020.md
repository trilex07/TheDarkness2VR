# Handoff: two-way controls sharing

2027-01-02, core020, SIDE, Codex, codex/core-pilot-0101, current worktree.
Steam baseline e641c9a5 unchanged. Dev parent 6c2f723. MAIN integration pending.

## Changes
VR settings panel, config, renderer and three tests. Core 0.20.0 headers and manifest.
First eligible VR menu offers a different layout. Other mods permits manual preview after refusal.
Import updates LeftHanded and SwapSticks together. Existing neutral gate commits the hand map.

## Evidence
MSVC x86 build.ps1 with pinned TXRFG 5aab7a2. DLL SHA256 667BDF98CF1BCCD7E9A7336567873DCA9E66478785A5D5C15DC18FD5EEF86881.
test/build_vr_settings.ps1 passed all ten suites including locked INI retry, consent, renderer and handoff.
Local logs in ../logs/core020-t.log and ../logs/core020-build.log. No offsets changed.

## Next steps
Headset check launch with another layout, decline, load manually, verify release and restart.
No game launch, install, installer release or baseline change.
