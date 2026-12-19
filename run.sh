#!/usr/bin/env bash
# London Amp Suite runner (Linux): builds if needed, then launches the standalone app.
#
#   ./run.sh               build (incremental) + run
#   ./run.sh --rebuild     wipe the build folder first
#   ./run.sh --build-only  build but don't launch
#   ./run.sh --debug       Debug build
#
# Extra CMake flags can be passed via LONDON_CMAKE_ARGS="...".
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"

BUILD_TYPE=Release; REBUILD=0; LAUNCH=1
for a in "$@"; do
  case "$a" in
    --rebuild)    REBUILD=1 ;;
    --build-only) LAUNCH=0 ;;
    --debug)      BUILD_TYPE=Debug ;;
    -h|--help)    sed -n '2,10p' "$0"; exit 0 ;;
    *) echo "Unknown option: $a" >&2; exit 2 ;;
  esac
done

BUILD_DIR="build"
[ "$BUILD_TYPE" = Debug ] && BUILD_DIR="build-debug"
APP="$BUILD_DIR/LondonAmpSuite_artefacts/$BUILD_TYPE/Standalone/London Amp Suite"

check_deps() {
missing=()
for t in cmake c++ pkg-config git; do command -v "$t" >/dev/null || missing+=("$t"); done
if command -v pkg-config >/dev/null; then
  for p in alsa freetype2 fontconfig x11 xrandr xinerama xcursor xext; do
    pkg-config --exists "$p" 2>/dev/null || missing+=("$p (dev)")
  done
fi
if [ ${#missing[@]} -gt 0 ]; then
  echo "Missing build requirements: ${missing[*]}"
  echo "On Ubuntu/Debian install them with:"
  echo "  sudo apt install build-essential cmake ninja-build pkg-config git libasound2-dev libfreetype-dev \\"
  echo "       libfontconfig1-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libxcomposite-dev"
  exit 1
fi

}

# ---- configure + build ----
[ "$REBUILD" = 1 ] && rm -rf "$BUILD_DIR"
# A build folder configured from another copy of the project (e.g. copied over) cannot be reused: start it fresh.
if [ -f "$BUILD_DIR/CMakeCache.txt" ] && ! grep -qxF "CMAKE_HOME_DIRECTORY:INTERNAL=$(pwd -P)" "$BUILD_DIR/CMakeCache.txt"; then
  echo "$BUILD_DIR/ was configured for another folder - starting it fresh."
  rm -rf "$BUILD_DIR"
fi
if [ ! -f "$BUILD_DIR/CMakeCache.txt" ]; then
  check_deps
  GEN=(); command -v ninja >/dev/null && GEN=(-G Ninja)
  # shellcheck disable=SC2086
  cmake -B "$BUILD_DIR" "${GEN[@]}" -DCMAKE_BUILD_TYPE="$BUILD_TYPE" ${LONDON_CMAKE_ARGS:-}
fi
cmake --build "$BUILD_DIR" --target LondonAmpSuite_Standalone --parallel

[ "$LAUNCH" = 1 ] || { echo "Built: $APP"; exit 0; }

# ---- launch ----
if grep -qi microsoft /proc/version 2>/dev/null; then
  echo "Note: running under WSL - USB audio interfaces are not visible here."
  echo "      For your interface, use run.bat on Windows."
fi
if [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then
  echo "No display found (DISPLAY/WAYLAND_DISPLAY unset) - cannot open the app window." >&2
  exit 1
fi
echo "Launching London Amp Suite... (Audio Settings button = choose your interface)"
exec "$APP"
