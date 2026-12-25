# Builds Darkness2VR d3d9.dll (x86) for The Darkness II.
param(
    [switch]$Install,
    [switch]$DiagnosticCapture,
    [string]$GameDir = "C:\Program Files (x86)\Steam\steamapps\common\Darkness II"
)

$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path

$sdkRoot = $env:OPENXR_SDK
if (-not $sdkRoot) { $sdkRoot = "C:\Users\Trilex\openxr-sdk" }
$inc = Join-Path $sdkRoot "include"
$libDir = Join-Path $sdkRoot "native\Win32\release\lib"
$binDir = Join-Path $sdkRoot "native\Win32\release\bin"
if (-not (Test-Path (Join-Path $libDir "openxr_loader.lib"))) {
    $libDir = Join-Path $sdkRoot "Win32\lib"
    $binDir = Join-Path $sdkRoot "Win32\bin"
}
foreach ($p in @($inc, $libDir, $binDir)) {
    if (-not (Test-Path $p)) { throw "OpenXR SDK path missing: $p (set OPENXR_SDK)" }
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = & $vswhere -latest -products Microsoft.VisualStudio.Product.BuildTools `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) {
    $vsPath = & $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
$vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvarsall.bat"

Push-Location $here
try {
    $pinned = Join-Path $here 'third_party\txrfg'
    $txfgRoot = if ($env:TXFG_WIN32_DIR) { $env:TXFG_WIN32_DIR }
                elseif (Test-Path "$pinned\include\txfg\txfg.h") { $pinned }
                else { '' }
    if ($txfgRoot -eq $pinned) {
        & cmake -S $pinned -B "$pinned\build-win32-md" -A Win32 -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL -DTXFG_BUILD_TESTS=OFF -DTXFG_WITH_FFX=OFF
        if ($LASTEXITCODE) { throw 'TXRFG Win32 configuration failed' }
        & cmake --build "$pinned\build-win32-md" --config Release --target txfg --parallel 3
        if ($LASTEXITCODE) { throw 'TXRFG Win32 build failed' }
    }
    $txfgLib = if ($txfgRoot) { Join-Path $txfgRoot 'build-win32-md\Release\txfg.lib' } else { '' }
    $txfgFlags = ''
    $txfgLink = ''
    if ($txfgLib -and (Test-Path $txfgLib)) {
        $txfgFlags = "/DDARKNESS2_TXFG=1 /I`"$txfgRoot\include`" "
        $txfgLink = " `"$txfgLib`""
        Write-Host "Darkness2VR: linking Win32 TXRFG from $txfgLib"
    } else {
        Write-Warning 'TXRFG library not found: this build has no frame generation.'
    }
    $captureDefine = if ($DiagnosticCapture) { "/DD2VR_MATCHED_CAPTURE=1 " } else { "" }
    $observerSources = if ($DiagnosticCapture) {
        'third_party\minhook\src\buffer.c third_party\minhook\src\hook.c third_party\minhook\src\trampoline.c third_party\minhook\src\hde\hde32.c '
    } else { '' }
    $cmd = "`"$vcvars`" x86 && cl /nologo /LD /EHsc /W3 /O2 /Zi /MD /std:c++17 " +
           $txfgFlags + $captureDefine + "/I`"$inc`" /I`"$here\src`" /Fe:d3d9.dll src\d3d9.cpp src\dlss\dlss_client.cpp src\dlss\dlss_gpu.cpp " + $observerSources +
           "/link /DEBUG /OPT:REF /OPT:ICF /MAP:d3d9.map /DEF:d3d9.def /LIBPATH:`"$libDir`" openxr_loader.lib dxgi.lib d3d11.lib user32.lib gdi32.lib shell32.lib xinput.lib" + $txfgLink
    cmd /c $cmd
    if ($LASTEXITCODE -ne 0) { throw "build failed" }
    Write-Host "Built: $(Join-Path $here 'd3d9.dll')"

    if ($Install) {
        if (-not (Test-Path -LiteralPath $GameDir)) { throw "Game dir not found: $GameDir" }
        & (Join-Path $here 'tools/assert-candidate-profile.ps1') -CandidateDll (Join-Path $here 'd3d9.dll') `
            -RenderIni @((Join-Path $here 'Darkness2VR.ini'),(Join-Path $GameDir 'Darkness2VR.ini')) `
            -DiagnosticIni (Join-Path $GameDir 'Darkness2VR-diagnostic.ini') | Out-Host
        $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
        $target = Join-Path $GameDir "d3d9.dll"
        if (Test-Path $target) {
            $bak = Join-Path $GameDir "d3d9.dll.off-$stamp"
            Copy-Item $target $bak -Force
            Write-Host "Backup: $bak"
        }
        Copy-Item (Join-Path $here "d3d9.dll") $target -Force
        Copy-Item (Join-Path $binDir "openxr_loader.dll") $GameDir -Force
        Copy-Item (Join-Path $here "Darkness2VR.ini") $GameDir -Force
        Copy-Item (Join-Path $here "third_party\openvr\LICENSE") (Join-Path $GameDir "Darkness2VR-OpenVR-LICENSE.txt") -Force
        $dlssHostOut = Join-Path $here "build\dlss_host"
        if (Test-Path (Join-Path $dlssHostOut "d2vr_dlss_host64.exe")) {
            $dlssGameDir = Join-Path $GameDir "d2vr_dlss"
            New-Item -ItemType Directory -Force -Path $dlssGameDir | Out-Null
            foreach ($f in @("d2vr_dlss_host64.exe", "nvngx_dlss.dll", "amd_fidelityfx_loader_dx12.dll", "amd_fidelityfx_upscaler_dx12.dll", "NOTICE.md", "NVIDIA-DLSS-LICENSE.txt", "AMD-FIDELITYFX-LICENSE.md")) {
                $srcFile = Join-Path $dlssHostOut $f
                if (Test-Path $srcFile) {
                    Copy-Item $srcFile (Join-Path $dlssGameDir $f) -Force
                }
            }
            Write-Host "Installed DLSS 4.5 / FSR helper to: $dlssGameDir"
        }
        Write-Host "Installed to: $GameDir"
    }
} finally {
    Pop-Location
}
