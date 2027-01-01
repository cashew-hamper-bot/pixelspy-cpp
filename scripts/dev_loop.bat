@echo off
rem Double-click me: pull, configure, build, run, log to clipboard.
rem Optional argument: target name (default pixelspy).
setlocal
cd /d "%~dp0.."
set TARGET=%~1
if "%TARGET%"=="" set TARGET=pixelspy
set EXTRA=
if /I "%~2"=="plugins" set EXTRA=-Plugins
if /I "%~2"=="stay" set EXTRA=-Stay
if /I "%~2"=="preload" set EXTRA=-Preload
if /I "%~3"=="plugins" set EXTRA=%EXTRA% -Plugins
if /I "%~3"=="stay" set EXTRA=%EXTRA% -Stay
if /I "%~3"=="preload" set EXTRA=%EXTRA% -Preload
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0dev_loop.ps1" -Target %TARGET% %EXTRA%
echo.
pause
