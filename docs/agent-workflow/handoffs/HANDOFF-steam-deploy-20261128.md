# Steam deployment of the simulator-verified update

**Date** 2026-11-28  
**Task ID** steam-deploy-20261128  
**Role** MAIN  
**Branch** codex/darkness2-simulator-integration-20261128  
**Worktree** C:/Users/Trilex/Darkness2VR-simulator-integration-20261128

Installed the DLL tested from source `26942d91` and published in Trilex
Mod Installer 1.1.5 catalog 1.1.33. The shared lab admitted the deployment
with Darkness II closed. Stage and Steam readback matched SHA-256
`55BB00D09AD16D11752DF0178A17B10330FDF5135C9B03C3E9BCB4199106C833`.

The frozen DLL-only deployment and rollback are under
`build/steam-deploy-20261128`. Verify either recognized installed state
with `Install.ps1 -VerifyOnly`. To roll back, acquire the MAIN shared lab
with the game closed, then run `Install.ps1 -Restore` from the package.
The prior DLL was copied and verified as
`E6B8B6058CBE07126753D0C799DD031CA81E152FAD3503D856B1AFA22A85A97B`.

The eight protected game files passed pre/post SHA-256 comparison,
including both INIs, the OpenXR loader and affected cache identities.
The 38 observed player profile files retained their hashes. The game
stayed closed and the lease was released. Physical headset acceptance
remains open. See `deployment-verified.json` in the frozen package.
