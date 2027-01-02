@echo off
setlocal
cd /d "%~dp0.."
git pull
cmake -S . -B build_cmake
cmake --build build_cmake --config Release --target pixelspy_gl_builder
build_cmake\Release\pixelspy_gl_builder.exe
pause
