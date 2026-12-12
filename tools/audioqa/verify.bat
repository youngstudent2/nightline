@echo off
setlocal
rem CPU-only audio QA. Build, render and measure in the disposable build tree.
set "PROJECT=%~dp0..\.."
set "OUT=%PROJECT%\build\audioqa"
if defined NIGHTLINE_AUDIOQA_OUT set "OUT=%NIGHTLINE_AUDIOQA_OUT%"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
pushd "%OUT%" || exit /b 1
set "VSLANG=1033"
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" goto :compile
if not defined WW_VS set "WW_VS=%VSINSTALLDIR%"
if defined WW_VS goto :setup
set "FINDER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%FINDER%" for /f "usebackq delims=" %%V in (`"%FINDER%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "WW_VS=%%V"
:setup
if not exist "%WW_VS%\VC\Auxiliary\Build\vcvars64.bat" goto :fail
call "%WW_VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || goto :fail
:compile
cl /nologo /W4 /MD /O2 /std:c++20 /EHsc /permissive- /utf-8 /fp:precise /DNOMINMAX /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /I"%PROJECT%\src" "%~dp0verify.cpp" "%PROJECT%\src\gameplay\NeonFlight.cpp" "%PROJECT%\src\world\WeatherSystem.cpp" /Fe:verify.exe /link xaudio2.lib ole32.lib || goto :fail
verify.exe > results.txt 2>&1
if errorlevel 1 (
    type results.txt
    goto :fail
)
type results.txt
for %%A in (canal storm west market-8s parade-8s hover-8s north-8s) do (
    ffmpeg.exe -loglevel error -y -f f32le -ar 48000 -ac 2 -i %%A.f32 -c:a pcm_s16le %%A.wav || goto :fail
    ffmpeg.exe -nostats -i %%A.wav -af ebur128=peak=true -f null - > %%A-loudness.txt 2>&1 || goto :fail
)
rem Match 480-frame video checks beginning at ticks 200, 1280 and 3800.
ffmpeg.exe -v error -y -ss 3.333333 -i canal.wav -t 8 -c:a pcm_s16le canal-8s.wav || goto :fail
ffmpeg.exe -v error -y -ss 21.333333 -i west.wav -t 8 -c:a pcm_s16le west-8s.wav || goto :fail
ffmpeg.exe -v error -y -ss 63.333333 -i west.wav -t 8 -c:a pcm_s16le west-finish-8s.wav || goto :fail
for %%A in (canal-8s west-8s west-finish-8s market-8s parade-8s hover-8s north-8s) do (
    ffprobe.exe -v error -show_entries stream=duration,sample_rate,channels,codec_name -of compact %%A.wav || goto :fail
)
popd
exit /b 0
:fail
popd
exit /b 1
