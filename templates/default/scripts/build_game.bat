@echo off
if not exist "..\bin" mkdir "..\bin"
zig c++ -target x86_64-windows-gnu -std=c++20 -O2 -shared -I"..\..\..\engine\src" game.cpp -o "..\bin\game.dll"
if %errorlevel% neq 0 (
    echo [VERO] Failed to build bin\game.dll
    exit /b 1
)
echo [VERO] Built bin\game.dll cleanly (hot-reload ready).
