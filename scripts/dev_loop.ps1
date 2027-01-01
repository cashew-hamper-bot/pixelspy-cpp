# dev_loop.ps1 - the merge/pull/build/run loop, minus the clicking.
#
# Browser merge stays manual (deliberately).  Everything after:
#   git pull -> cmake configure -> build -> run -> clipboard
#
# Usage (from repo root):
#   powershell -ExecutionPolicy Bypass -File scripts\dev_loop.ps1
#   ... -Target pixelspy_fast -Config Release -Image test\hopper.jpg
#
# Output (build tail + waypoints) lands on the clipboard, ready
# to paste into chat.

param(
    [string]$Target = "pixelspy",
    [string]$Config = "Release",
    [string]$Image  = "test\hopper.jpg"
)

$ErrorActionPreference = "Continue"
$PSNativeCommandUseErrorActionPreference = $false
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo
$log = @()

function Step($name, $block) {
    Write-Host "== $name ==" -ForegroundColor Cyan
    $out = & $block 2>&1 | Out-String
    Write-Host $out
    $script:log += "== $name ==`n$out"
    if ($LASTEXITCODE -ne 0) {
        $script:log | Set-Clipboard
        Write-Host "FAILED at $name (exit $LASTEXITCODE); log on clipboard" `
            -ForegroundColor Red
        exit $LASTEXITCODE
    }
}

Step "git pull" { git pull }
Step "cmake configure" { cmake -S . -B build_cmake }
Step "cmake build $Target $Config" {
    cmake --build build_cmake --config $Config --target $Target
}
$exe = "build_cmake\$Config\$Target.exe"
$env:PIXELSPY_EXIT_AFTER_FIRST_LIGHT = "1"
# cmd /c so stderr waypoints are plain text, not PowerShell
# NativeCommandError records.
Step "run $exe $Image" { cmd /c "$exe $Image 2>&1" }
Remove-Item Env:PIXELSPY_EXIT_AFTER_FIRST_LIGHT

$log | Set-Clipboard
Write-Host "Done. Full log on clipboard." -ForegroundColor Green
