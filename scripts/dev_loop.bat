@echo off
rem Double-click me.  Runs the whole experiment sequence:
rem   1. plain        (baseline waypoints)
rem   2. preload      (qwindows plugin preloaded in loader)
rem   3. plugins      (QT_DEBUG_PLUGINS dice of QApplication)
rem   4. stay         (past first light; close window to finish)
rem Combined log lands on the clipboard at the end.
setlocal
cd /d "%~dp0.."
set LOG=%TEMP%\pixelspy_dev_loop.log
del /q "%LOG%" 2>nul
set PS=powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0dev_loop.ps1" -LogFile "%LOG%"
echo ===== 1/4 plain =====
%PS%
echo ===== 2/4 preload =====
%PS% -Preload
echo ===== 3/4 plugins =====
%PS% -Plugins
echo ===== 4/4 stay - close the PixelSpy window to finish =====
%PS% -Stay
type "%LOG%" | clip
echo.
echo Combined log on clipboard. Paste it in chat.
pause
