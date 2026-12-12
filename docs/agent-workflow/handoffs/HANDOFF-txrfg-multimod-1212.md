# TXRFG timing and Win32 library

Task txrfg-multimod-1212, MAIN offline, Codex, 2026-12-12.
Branch codex/txrfg-multimod-20261212, current worktree.
Built on b512e04e (TXRFG integration). Accepted Steam baseline listed
separately in BASELINE.md. Ready for review. Changes in build.ps1,
src/txfg_xr_runtime.h and the submodule. Keep the independent DLAA work
separate. An isolated copy of its in-progress bridge also passed the
interop test with the timing change. A combined DLL was not tested.

Run `git submodule update --init third_party/txrfg` for the pinned
5aab7a2 checkout. For an existing build check the cached external path
or configure a new build tree. No player defaults or installed files changed.
For an unusually long native pair, using the smoothed interval alone
overstates velocity. Divide by the larger of measured and filtered times.
Preserve existing admission limits, resets and damping on short frames.
The x86 colour path keeps depth and neural repair off. It adds no waits.
The default build script builds the initialized Win32 submodule with /MD.
TXFG_WIN32_DIR remains an explicit override. Release DLL and D3D11 test
built against the same pinned Win32 library. The synthetic runtime test
submitted 100 native and 98 generated frames. No game or headset run.
PE32 /O2 SHA-256 796b51c346a3994584b390b66c36f0c1614e4ba2e6e9fb548f7a7e46338f40e8
