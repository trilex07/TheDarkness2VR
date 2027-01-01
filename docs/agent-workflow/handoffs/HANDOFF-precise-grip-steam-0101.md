# Steam verification | Darkness II VR 1.1.10

2027-01-01. Mod ff39e0e, installer f060130. Package SHA-256
D24FAD9B511AB50F442875D5925FBF3632F64B66D5B765155FB263B205346A42.
Input DLL 0FFCAC14CA452D31FA8215CB6883DE956B22590CFFC7B39BC0E35655E3B54441.
Used the packaged profiles with only the simulator section added to diagnostics.

Direct private launches stopped at Steam initialization. Kept the running
Steam client. Reused the Dec 26 labkit.steam(67370, 'DarknessII') route
with the shared lease, file backups and a write guard over the save tree.
Local reproduction from D:/projekty/_tools/d2-pacing-1228 uses
python -B steamtest.py FRESHNAME with the package under
D:/projekty/d2-installer-0101/artifacts/precision. Steam launch requires
exclusive MAIN authorization. Use a fresh name and verify Continue before
pressing A. Original evidence in steam1/ includes input.json, xrsim.log
(command order), capture/*.json, grip.log, checksums.txt and DONE.json.

Steam PID 24912 (game), Quest 3 simulator FOCUSED. Warehouse checkpoint.
The canister on the floor was picked up with hand yaw -20 and pitch -42.
A second press 289 ms after the first armed request 1 before pickup settled.
It did not launch the prop. With the cylinder visibly held, yaw +12 on the
head, -22/+3 on the hand, a 110 ms press produced request 2.
NativeThrow APPLIED for the same entity 25E4ABC0, normalized direction
(0.374,0.052,0.926), speed 100, followed by Empty. Frames held, hit and
result show the cylinder leaving and an explosion to the right. Two empty
110 ms grips spaced 308 ms apart produced two grab pulses and no throw.
No crane cabin hit, mission completion or physical headset claim.

The simulator wrote state.json beside its manifest, colliding with the
lab wrapper's state file. Use the per-run xr subfolder for the manifest
as in the corrected harness. The simulator resumed after STOPPING. The
test process was stopped by PID and creation time, then the separate
recovery manifest restored the backup set after wrapper cleanup failed.
Verified 94 protected hashes independently, including original Steam DLL
0C673A77BD265DCF61F5F5F01CCB4D86176657D9EE29EC5AEAB6E264B65B9A25
and CONTINUE.SAV D0047B75A638D5F48BE5BA7F19D78CC0791609AC3EE6013415EC84B3D269C160.
Lease released. No clean-exit claim.
