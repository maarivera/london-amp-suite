@echo off
REM Builds London Amp Suite (Standalone .exe + VST3) on Windows.
REM Needs: Visual Studio 2022 (or Build Tools) with "Desktop development with C++", CMake 3.22+, Git.
REM ASIO is enabled by default (the Steinberg ASIO SDK is downloaded automatically).
REM Use a local SDK copy:  build-windows.bat C:\path\to\asiosdk
setlocal
set ASIO_ARG=
if not "%~1"=="" set ASIO_ARG=-DASIO_SDK_DIR="%~1"
cmake -B build-win -G "Visual Studio 17 2022" -A x64 %ASIO_ARG% || exit /b 1
cmake --build build-win --config Release --parallel || exit /b 1
echo.
echo Standalone: build-win\LondonAmpSuite_artefacts\Release\Standalone\London Amp Suite.exe
echo VST3:       build-win\LondonAmpSuite_artefacts\Release\VST3\London Amp Suite.vst3
