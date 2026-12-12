# DLAA performance test 2026-12-12

Offline only. No installation. Base 11a754f8 with current working sources overlaid for the diagnostic build. The current simulator log used DLAA K at 1280x1400 with about 0.55 ms GPU time per eye inside the helper. It does not measure a headset frame.

[Render] DlssStereoBatch=1 stages both eyes before one flush, with separate copies of the motion guides before the scratch surfaces are reused. The default remains off. The protocol and helper are unchanged.

Run tools/dlaa_pair_test.cpp as an x86 client against the installed 64-bit helper in an isolated folder. Arguments are helper path, writable data folder, width and height. On RTX 5070 with runtime 310.9.1.0, 1280x1400 K stereo wall time with GPU drain went from 1.95 to 1.71 ms, then 1.97 to 1.91 ms on repeat. All sampled eye tags passed. This excludes scene and guide generation. The gain varies and does not establish a cause for the reported large slowdown. Next measurement requires matching gameplay with DLAA off, F, and K with scene timing and XR missed frames.
