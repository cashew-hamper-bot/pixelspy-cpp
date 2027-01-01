@echo off
rem Double-click me: pull, configure, build, run, log to clipboard.
rem Optional argument: target name (default pixelspy).
setlocal
cd /d "%~dp0"
set TARGET=%~1
if "%TARGET%"=="" set TARGET=pixelspy
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\dev_loop.ps1" -Target %TARGET%
echo.
pause
