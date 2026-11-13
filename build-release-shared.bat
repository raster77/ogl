@echo off
rem Release build with MinGW (MSYS2 ucrt64), shared libraries (GL2D_BUILD_SHARED=ON): libengine.dll,
rem libengine-audio.dll, glfw3.dll, libglad.dll, libimgui.dll. Every executable and DLL lands in
rem build-release-shared\bin.
setlocal

set "MINGW_BIN=C:\msys64\ucrt64\bin"
if not exist "%MINGW_BIN%\g++.exe" (
    echo [error] g++ not found in %MINGW_BIN%. Install MSYS2 with the ucrt64 toolchain:
    echo         pacman -S mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
    exit /b 1
)

rem ucrt64 first: Git for Windows ships an older, msvcrt-based libstdc++ that must not be picked up
rem (see "Build" in CLAUDE.md).
set "PATH=%MINGW_BIN%;%PATH%"
cd /d "%~dp0"

cmake -S . -B build-release-shared -G Ninja ^
    -DCMAKE_BUILD_TYPE=Release ^
    -DGL2D_BUILD_SHARED=ON ^
    -DCMAKE_C_COMPILER=gcc ^
    -DCMAKE_CXX_COMPILER=g++ || goto :fail

cmake --build build-release-shared --parallel || goto :fail

echo.
echo [ok] Shared release build in build-release-shared\bin
exit /b 0

:fail
echo.
echo [error] Shared release build failed
exit /b 1
