@echo off
REM London Amp Suite runner (Windows): builds if needed, then launches the standalone app.
REM
REM   run.bat                         build (incremental) + run
REM   run.bat --rebuild               wipe the build folder first
REM   run.bat --build-only            build but don't launch
REM   run.bat --no-asio               build without ASIO (WASAPI/DirectSound only)
REM
REM Requires Visual Studio 2022 (or Build Tools) with "Desktop development with C++", and Git.
REM CMake is taken from PATH, or from the copy bundled with Visual Studio.
setlocal
cd /d "%~dp0"

set BUILD_DIR=build-win
set REBUILD=0
set LAUNCH=1
set ASIO_ARG=

:parse
if "%~1"=="" goto parsed
if /i "%~1"=="--rebuild"    (set REBUILD=1& shift & goto parse)
if /i "%~1"=="--build-only" (set LAUNCH=0& shift & goto parse)
if /i "%~1"=="--no-asio"    (set ASIO_ARG=-DLONDON_ASIO=OFF& set REBUILD=1& shift & goto parse)
if /i "%~1"=="--help"       (findstr /b "REM" "%~f0" & exit /b 0)
echo Unknown option: %~1
exit /b 2
:parsed

REM ---- find cmake (PATH first, then the copy bundled with Visual Studio) ----
set "CMAKE=cmake"
where cmake >nul 2>nul
if not errorlevel 1 goto havecmake
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto nocmake
set "VSPATH="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
if not defined VSPATH goto nocompiler
set "CMAKE=%VSPATH%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" goto nocmake
:havecmake
echo Using CMake: %CMAKE%

if exist "JUCE\CMakeLists.txt" goto havejuce
where git >nul 2>nul
if not errorlevel 1 goto havejuce
echo Git is required to download JUCE. Install it from https://git-scm.com/ or place JUCE in .\JUCE
exit /b 1
:havejuce

REM ---- configure + build ----
if "%REBUILD%"=="1" if exist "%BUILD_DIR%" rmdir /s /q "%BUILD_DIR%"
if exist "%BUILD_DIR%\CMakeCache.txt" goto configured
"%CMAKE%" -B "%BUILD_DIR%" -A x64 %ASIO_ARG%
if errorlevel 1 goto fail
:configured
"%CMAKE%" --build "%BUILD_DIR%" --config Release --target LondonAmpSuite_Standalone --parallel
if errorlevel 1 goto fail

set APP=%BUILD_DIR%\LondonAmpSuite_artefacts\Release\Standalone\London Amp Suite.exe
if "%LAUNCH%"=="1" goto launch
echo Built: %APP%
exit /b 0

:launch

echo Launching London Amp Suite...
echo In Audio Settings pick type "ASIO" and your interface's driver (e.g. HOTONE AUDIO USB Audio Device).
start "" "%APP%"
exit /b 0

:nocompiler
echo No Visual Studio C++ compiler found.
echo Install Visual Studio 2022 Community or "Build Tools for Visual Studio 2022" from
echo https://visualstudio.microsoft.com/downloads/ and tick "Desktop development with C++".
exit /b 1

:nocmake
echo CMake not found. Install Visual Studio 2022 with "Desktop development with C++"
echo (it includes CMake) or install CMake from https://cmake.org/download/
exit /b 1

:fail
echo Build failed.
exit /b 1
