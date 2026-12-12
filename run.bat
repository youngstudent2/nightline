@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
if not exist "build\WindwardWitch.exe" (
    echo Run build.bat first. See docs/BUILD.md. 1>&2
    popd
    exit /b 1
)
"build\WindwardWitch.exe" %*
set "WW_RESULT=%ERRORLEVEL%"
popd
exit /b %WW_RESULT%
