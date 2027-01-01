@echo off
rem Double-click me.  Sequence: plain x3, platform-env x3, stay.
rem (preload/plugins experiments concluded; see git history.)
rem Combined log lands on the clipboard at the end.
setlocal
cd /d "%~dp0.."
set LOG=%TEMP%\pixelspy_dev_loop.log
del /q "%LOG%" 2>nul
set PS=powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0dev_loop.ps1" -LogFile "%LOG%"
echo ===== plain 1/3 =====
%PS%
echo ===== plain 2/3 =====
%PS%
echo ===== plain 3/3 =====
%PS%
echo ===== platform-env 1/3 =====
%PS% -PlatformEnv
echo ===== platform-env 2/3 =====
%PS% -PlatformEnv
echo ===== platform-env 3/3 =====
%PS% -PlatformEnv
echo ===== stay - close the PixelSpy window to finish =====
%PS% -Stay
type "%LOG%" | clip
echo.
echo Combined log on clipboard. Paste it in chat.
pause
