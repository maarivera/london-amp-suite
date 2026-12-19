@echo off
REM Builds the Windows packages in dist\:
REM   LondonAmpSuite-<version>-x64.msi            installer (Windows Installer / WiX)
REM   LondonAmpSuite-<version>-Portable-x64.zip   no install: unzip and run
REM
REM   make-installer.bat            build app + VST3 (with ASIO) and package them
REM   make-installer.bat --no-asio  same, without ASIO
REM
REM Code signing (optional): set LONDON_SIGN_ARGS to the signtool arguments that select your certificate first, e.g.
REM   set LONDON_SIGN_ARGS=/sha1 0123456789ABCDEF0123456789ABCDEF01234567
REM The .exe and the VST3 are signed before packaging, then the MSI. See "Code signing" in README.md.
REM
REM Needs: Visual Studio 2022 Build Tools ("Desktop development with C++"), Git, .NET SDK 8 (for the WiX Toolset).
REM   winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.VC.CMake.Project --includeRecommended"
REM   winget install Microsoft.DotNet.SDK.8
REM WiX Toolset 5 is installed automatically (as a dotnet tool) when it is missing.
setlocal
cd /d "%~dp0"
set BUILD_DIR=build-win
set ASIO_ARG=
if /i "%~1"=="--no-asio" set ASIO_ARG=-DLONDON_ASIO=OFF

REM ---- find cmake (PATH first, then the copy bundled with Visual Studio) ----
set "CMAKE=cmake"
where cmake >nul 2>nul
if not errorlevel 1 goto havecmake
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto nocompiler
set "VSPATH="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
if not defined VSPATH goto nocompiler
set "CMAKE=%VSPATH%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" goto nocompiler
:havecmake

REM ---- find (or install) the WiX Toolset 5 ----
set "WIX=%USERPROFILE%\.dotnet\tools\wix.exe"
if exist "%WIX%" goto havewix
where dotnet >nul 2>nul
if errorlevel 1 goto nodotnet
echo Installing the WiX Toolset 5 ...
dotnet tool install --global wix --version 5.0.2
if not exist "%WIX%" goto nodotnet
:havewix
REM the UI extension (wizard pages); a no-op when it is already there
"%WIX%" extension add -g WixToolset.UI.wixext/5.0.2 >nul

REM ---- configure (always, so signing settings and newly installed tools are picked up) + build + package ----
"%CMAKE%" -B "%BUILD_DIR%" -A x64 %ASIO_ARG% "-DWIX_EXECUTABLE=%WIX%" "-DLONDON_SIGN_ARGS=%LONDON_SIGN_ARGS%"
if errorlevel 1 goto fail
"%CMAKE%" --build "%BUILD_DIR%" --config Release --target dist --parallel
if errorlevel 1 goto fail

echo.
echo Packages created in: %~dp0dist
dir /b "%~dp0dist\*.msi" "%~dp0dist\*Portable*.zip"
if not defined LONDON_SIGN_ARGS echo NOTE: not code-signed (LONDON_SIGN_ARGS not set) - Windows SmartScreen will warn on other PCs.
exit /b 0

:nocompiler
echo No Visual Studio C++ compiler found. Install the Build Tools with:
echo   winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.VC.CMake.Project --includeRecommended"
exit /b 1

:nodotnet
echo The WiX Toolset needs the .NET SDK. Install it with:
echo   winget install Microsoft.DotNet.SDK.8
echo then open a new terminal and run make-installer.bat again.
exit /b 1

:fail
echo Package build failed.
exit /b 1
