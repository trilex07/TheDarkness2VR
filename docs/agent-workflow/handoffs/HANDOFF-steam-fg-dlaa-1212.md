# Steam rendering test, 2026-12-12

MAIN, task steam-fg-dlaa-1212, branch codex/steam-fg-dlaa-1212.
Preserve the tested 0d985863 DLAA candidate including the local integration
overlay from darkness2-dlaa-txrfg (existing input, replay and wheel changes
included for parity). Pin TXRFG 5aab7a2 and port the 8c13757f native
interval guard to the Win32 presenter. No change to player configuration.
DLAA remains full-eye. Stereo batching is optional under Render/DlssStereoBatch.

Build with TXFG_WIN32_DIR set to the pinned Win32 MD build and run
build.ps1 -DiagnosticCapture. Protected native profile verified.
D3D11 bridge, stereo synthesis and paired NGX tests passed offline.
Steam DLL 0C673A77BD265DCF61F5F5F01CCB4D86176657D9EE29EC5AEAB6E264B65B9A25.
Original binaries and logs are in the local Steam-FG-DLAA-1212 deployment.
No game launch or physical acceptance in this task.
