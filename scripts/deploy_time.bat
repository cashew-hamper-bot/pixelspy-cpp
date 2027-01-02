@echo off
rem Clean-Qt deployment timing: windeployqt release DLLs beside
rem exe, Qt bin removed from PATH, then time first light.
setlocal
cd /d %~dp0..
git pull
cmake -S . -B build_cmake -G "Visual Studio 17 2022" -A x64
cmake --build build_cmake --config Release --target pixelspy_raster pixelspy
if exist deploy_probe rmdir /s /q deploy_probe
mkdir deploy_probe
copy build_cmake\Release\pixelspy_raster.exe deploy_probe\
copy build_cmake\Release\pixelspy.exe deploy_probe\
for /d %%Q in (O:\Qt\6.*\msvc2022_64 C:\Qt\6.*\msvc2022_64) do set QTDIR=%%Q
echo Qt: %QTDIR%
%QTDIR%\bin\windeployqt.exe --release --no-translations deploy_probe\pixelspy_raster.exe
%QTDIR%\bin\windeployqt.exe --release --no-translations deploy_probe\pixelspy.exe
dir deploy_probe
rem Strip Qt from PATH for timing runs
set PATH=%PATH:O:\Qt\6.8.3\msvc2022_64\bin;=%
cd scripts
python time_first_light.py ..\deploy_probe\pixelspy_raster.exe "%CD%\..\test\hopper.jpg" > %TEMP%\deploy_time.log 2>&1
python time_first_light.py ..\deploy_probe\pixelspy.exe "%CD%\..\test\hopper.jpg" >> %TEMP%\deploy_time.log 2>&1
type %TEMP%\deploy_time.log
clip < %TEMP%\deploy_time.log
pause
