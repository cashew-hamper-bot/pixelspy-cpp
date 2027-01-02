@echo off
rem Double-click me.  Sequence: plain x3, platform-env x3, stay.
rem (preload/plugins experiments concluded; see git history.)
rem Combined log lands on the clipboard at the end.
setlocal
cd /d "%~dp0.."
set LOG=%TEMP%\pixelspy_dev_loop.log
del /q "%LOG%" 2>nul
set PS=powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0dev_loop.ps1" -LogFile "%LOG%"
echo ===== stay 1/1 =====
%PS% -Stay
type "%LOG%" | clip
echo.
echo Combined log on clipboard. Paste it in chat.
pause
