@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
set "WW_CONFIG=Release"
set "WW_TARGET="
if /i "%~1"=="tests" set "WW_TARGET=--target WindwardWitchTests DepthTilesTests"
if /i "%~1"=="debug" set "WW_CONFIG=Debug"
if /i "%~1"=="release" goto :discover
if "%~1"=="" goto :discover
if defined WW_TARGET goto :discover
if "%WW_CONFIG%"=="Debug" goto :discover
echo Usage: build.bat [release^|debug^|tests] 1>&2
goto :fail

:discover
if defined WW_VS goto :setup
if defined VSINSTALLDIR set "WW_VS=%VSINSTALLDIR%"
if defined WW_VS goto :setup
set "WW_VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%WW_VSWHERE%" goto :missing_vs
for /f "usebackq delims=" %%V in (`"%WW_VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "WW_VS=%%V"
if not defined WW_VS goto :missing_vs

:setup
if not exist "%WW_VS%\VC\Auxiliary\Build\vcvars64.bat" goto :missing_vs
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" if /i "%VSINSTALLDIR%"=="%WW_VS%" goto :tools
call "%WW_VS%\VC\Auxiliary\Build\vcvars64.bat" || goto :fail

:tools
rem Prefer the tools from Visual Studio, with standalone installations on PATH as a fallback.
set "WW_CMAKE=%WW_VS%\Common7\IDE\CommonExtensions\Microsoft\CMake"
set "PATH=%WW_CMAKE%\CMake\bin;%WW_CMAKE%\Ninja;%PATH%"
set "VSLANG=1033"
where.exe cmake.exe >nul 2>nul || goto :missing_tools
where.exe ninja.exe >nul 2>nul || goto :missing_tools
cmake.exe -S . -B build -G Ninja "-DCMAKE_BUILD_TYPE=%WW_CONFIG%" -DBUILD_TESTING=ON || goto :fail
cmake.exe --build build %WW_TARGET% || goto :fail
if defined WW_TARGET (
    ctest.exe --test-dir build --output-on-failure || goto :fail
)
popd
exit /b 0

:missing_vs
echo Install Visual Studio 2022 or Build Tools with Desktop development with C++. See docs/BUILD.md. 1>&2
goto :fail
:missing_tools
echo Install CMake 3.24+ and Ninja or the C++ CMake tools for Windows. See docs/BUILD.md. 1>&2
:fail
popd
exit /b 1
