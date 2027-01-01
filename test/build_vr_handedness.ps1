param([string]$OutputDir)
$ErrorActionPreference='Stop'
$here=Split-Path -Parent $MyInvocation.MyCommand.Path
if(!$OutputDir){$OutputDir=Join-Path $env:TEMP 'd2vr-handedness'}
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$source=Get-Content -LiteralPath (Join-Path $here '../src/d3d9.cpp') -Raw
function Slice([string]$from,[string]$to,[string]$name) {
    $start=$source.IndexOf($from);$end=if($start -ge 0){$source.IndexOf($to,$start)}else{-1}
    if($start -lt 0 -or $end -le $start){throw "Actual source missing: $name"}
    [IO.File]::WriteAllText((Join-Path $OutputDir $name),$source.Substring($start,$end-$start))
}
Slice '    float lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0;' '    // Menu input ownership is decided before' 'actual_controller_read.inl'
Slice 'static WORD GestureButtons(const XINPUT_GAMEPAD& gp) {' 'static XrVector3f HeadRelativeTentacleStroke(' 'actual_gesture_buttons.inl'
$vs=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vc=Join-Path $vs 'VC/Auxiliary/Build/vcvarsall.bat'
$sdk=if($env:OPENXR_SDK){$env:OPENXR_SDK}else{Join-Path $HOME 'openxr-sdk'}
$test=Join-Path $here 'vr_handedness_test.cpp'
Push-Location $OutputDir
try {
    cmd /c "`"$vc`" x86 && cl /nologo /EHsc /W3 /O2 /MD /std:c++17 /I`"$sdk/include`" /I`"$OutputDir`" `"$test`" /Fe:handedness.exe"
    if($LASTEXITCODE){throw 'Handedness test build failed'}
    & (Join-Path $OutputDir 'handedness.exe')
    if($LASTEXITCODE){throw 'Handedness test failed'}
} finally {Pop-Location}
