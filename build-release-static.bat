@echo off
rem Release build with MinGW (MSYS2 ucrt64), static libraries: engine/engine-audio and their deps
rem are linked into each executable. Output: build-release-static\examples\<name>\<name>.exe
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

cmake -S . -B build-release-static -G Ninja ^
    -DCMAKE_BUILD_TYPE=Release ^
    -DGL2D_BUILD_SHARED=OFF ^
    -DCMAKE_C_COMPILER=gcc ^
    -DCMAKE_CXX_COMPILER=g++ || goto :fail

cmake --build build-release-static --parallel || goto :fail

echo.
echo [ok] Static release build in build-release-static
exit /b 0

:fail
echo.
echo [error] Static release build failed
exit /b 1
