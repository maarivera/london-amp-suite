#!/usr/bin/env bash
# Builds London Amp Suite (Standalone + VST3) on Linux.
# Needs: sudo apt install build-essential cmake ninja-build pkg-config libasound2-dev \
#        libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev libxinerama-dev \
#        libxcursor-dev libxext-dev libxcomposite-dev libjack-jackd2-dev
set -euo pipefail
cd "$(dirname "$0")"
BUILD_DIR=build
# A build folder configured from another copy of the project (e.g. copied over) cannot be reused: start it fresh.
if [ -f "$BUILD_DIR/CMakeCache.txt" ] && ! grep -qxF "CMAKE_HOME_DIRECTORY:INTERNAL=$(pwd -P)" "$BUILD_DIR/CMakeCache.txt"; then
  echo "$BUILD_DIR/ was configured for another folder - starting it fresh."
  rm -rf "$BUILD_DIR"
fi
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
echo "Standalone: build/LondonAmpSuite_artefacts/Release/Standalone/London Amp Suite"
echo "VST3:       build/LondonAmpSuite_artefacts/Release/VST3/London Amp Suite.vst3"
