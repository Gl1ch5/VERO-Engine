@echo off
setlocal enabledelayedexpansion

REM VERO Engine Native Addon Builder (v0.6.2.6)
REM Usage:
REM   build_addon.bat <source.cpp> <output.dll> [extra_compiler_flags...]
REM Example:
REM   build_addon.bat addons\my_fx\main.cpp addons\my_fx\my_fx.dll

if "%~2"=="" (
    echo Usage: build_addon.bat ^<source.cpp^> ^<output.dll^> [extra flags]
    exit /b 1
)

set "SRC=%~1"
set "OUT=%~2"
set "SDK_INC=%~dp0include"

shift
shift
set "EXTRA="
:loop_args
if "%~1"=="" goto done_args
set "EXTRA=!EXTRA! %~1"
shift
goto loop_args
:done_args

REM 1. Prefer VERO Launcher managed Zig C++ toolchain (%LOCALAPPDATA%\VERO\toolchain\zig\zig.exe)
set "VERO_ZIG=%LOCALAPPDATA%\VeroEngine\toolchain\zig\zig.exe"
if not exist "%VERO_ZIG%" set "VERO_ZIG=%LOCALAPPDATA%\VERO\toolchain\zig\zig.exe"
if exist "%VERO_ZIG%" (
    echo [VERO SDK] Building with VERO Zig C++: %VERO_ZIG%
    "%VERO_ZIG%" c++ -target x86_64-windows-gnu -std=c++20 -O2 -shared -I"%SDK_INC%" "%SRC%" -o "%OUT%" %EXTRA%
    exit /b %errorlevel%
)

REM 2. Check zig in PATH
where zig >nul 2>nul
if %errorlevel%==0 (
    echo [VERO SDK] Building with PATH zig c++
    zig c++ -target x86_64-windows-gnu -std=c++20 -O2 -shared -I"%SDK_INC%" "%SRC%" -o "%OUT%" %EXTRA%
    exit /b %errorlevel%
)

REM 3. Check clang++ in PATH
where clang++ >nul 2>nul
if %errorlevel%==0 (
    echo [VERO SDK] Building with clang++
    clang++ -std=c++20 -O2 -shared -I"%SDK_INC%" "%SRC%" -o "%OUT%" %EXTRA%
    exit /b %errorlevel%
)

REM 4. Check MSVC cl.exe in PATH
where cl >nul 2>nul
if %errorlevel%==0 (
    echo [VERO SDK] Building with MSVC cl.exe
    cl /nologo /std:c++20 /O2 /LD /I"%SDK_INC%" "%SRC%" /Fe:"%OUT%" %EXTRA%
    exit /b %errorlevel%
)

echo [VERO SDK] ERROR: No C++ compiler found!
echo Install Zig C++ Toolchain in 1 click from VERO Launcher ^> Agent tab, or install clang++/MSVC.
exit /b 1
