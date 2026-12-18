# Automated stereo validation gate — must PASS before headset candidates.
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$repo = Split-Path -Parent $root
$results = @()

function Gate($name, $script) {
    Write-Host "=== $name ===" -ForegroundColor Cyan
    & $script
    if ($LASTEXITCODE -ne 0) { throw "$name FAILED" }
    $script:results += "[PASS] $name"
}

Gate "stereo_math_test" (Join-Path $repo "test\build_math_test.ps1")
Gate "stereo_geometry_suite" (Join-Path $root "stereo-math-tests\build.ps1")
Gate "vr_frame_test" (Join-Path $repo "test\build_vr_test.ps1")

Write-Host ""
Write-Host "STEREO VALIDATION SUMMARY" -ForegroundColor Green
$results | ForEach-Object { Write-Host $_ }
Write-Host "Total gates: $($results.Count) - ALL PASS"
