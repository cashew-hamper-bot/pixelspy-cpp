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
    [string]$Image  = "test\hopper.jpg",
    [switch]$Plugins,
    [switch]$Stay,
    [switch]$Preload,
    [string]$LogFile = "",
    [switch]$PlatformEnv
)

$ErrorActionPreference = "Continue"
$PSNativeCommandUseErrorActionPreference = $false
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo
$log = @()

function Step($name, $command) {
    Write-Host "== $name ==" -ForegroundColor Cyan
    # cmd /c: native stderr (git progress, waypoints) stays plain
    # text instead of PowerShell NativeCommandError records.
    $out = cmd /c "$command 2>&1" | Out-String
    Write-Host $out
    $script:log += "== $name ==`n$out"
    if ($LASTEXITCODE -ne 0) {
        if ($LogFile) { $script:log | Out-File -Append -Encoding utf8 $LogFile } else { $script:log | Set-Clipboard }
        Write-Host "FAILED at $name (exit $LASTEXITCODE); log on clipboard" `
            -ForegroundColor Red
        exit $LASTEXITCODE
    }
}

Step "git pull" "git pull"
Step "cmake configure" "cmake -S . -B build_cmake"
Step "cmake build $Target $Config" `
    "cmake --build build_cmake --config $Config --target $Target"
$exe = "build_cmake\$Config\$Target.exe"
if (-not $Stay) { $env:PIXELSPY_EXIT_AFTER_FIRST_LIGHT = "1" }
if ($Plugins) { $env:QT_DEBUG_PLUGINS = "1" }
if ($Preload) { $env:PIXELSPY_PRELOAD_QT = "1" }
if ($PlatformEnv) { $env:QT_QPA_PLATFORM = "windows" }
Step "run $exe $Image" "$exe $Image"
Remove-Item Env:PIXELSPY_EXIT_AFTER_FIRST_LIGHT -ErrorAction SilentlyContinue

if ($LogFile) {
    $log | Out-File -Append -Encoding utf8 $LogFile
} else {
    $log | Set-Clipboard
}
Write-Host "Done." -ForegroundColor Green
