param([Parameter(Mandatory)][int]$GamePid,[byte]$Key=13)
$ErrorActionPreference='Stop'
Add-Type @"
using System; using System.Runtime.InteropServices;
public class D2TestInput {
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll")] public static extern void keybd_event(byte v, byte s, uint f, UIntPtr e);
}
"@
$p=Get-Process -Id $GamePid
if ($p.ProcessName -ne 'DarknessII' -or $p.MainWindowHandle -eq 0) { throw 'Expected DarknessII window' }
[D2TestInput]::SetForegroundWindow($p.MainWindowHandle) | Out-Null
Start-Sleep -Milliseconds 400
if ([D2TestInput]::GetForegroundWindow() -ne $p.MainWindowHandle) { throw 'Game not foreground' }
[D2TestInput]::keybd_event($Key,0,0,[UIntPtr]::Zero)
Start-Sleep -Milliseconds 80
[D2TestInput]::keybd_event($Key,0,2,[UIntPtr]::Zero)
Write-Output "$(Get-Date -Format o) pid=$GamePid key=$Key"
