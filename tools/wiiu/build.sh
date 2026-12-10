#!/usr/bin/env bash
# Configure and build pingus.rpx / pingus.wuhb for the Wii U.
# Usage: tools/wiiu/build.sh [BUILD_DIR] [extra cmake args...]
# Requires the dependencies from tools/wiiu/build-deps.sh.
set -euo pipefail

: "${DEVKITPRO:=/opt/devkitpro}"
export DEVKITPRO
export DEVKITPPC="${DEVKITPPC:-$DEVKITPRO/devkitPPC}"

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${1:-$REPO_DIR/build-wiiu}"; shift || true
DEPS="${PINGUS_WIIU_DEPS:-$REPO_DIR/wiiu-deps}"

if [[ ! -x "$DEPS/bin/powerpc-eabi-pkg-config" ]]; then
  echo "error: Wii U dependencies not found in $DEPS, run tools/wiiu/build-deps.sh first" >&2
  exit 1
fi

cmake -S "$REPO_DIR" -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/WiiU.cmake" \
  -DCMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE:-Release}" \
  -DCMAKE_PREFIX_PATH="$DEPS" \
  -DPKG_CONFIG_EXECUTABLE="$DEPS/bin/powerpc-eabi-pkg-config" \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  "$@"
cmake --build "$BUILD_DIR" -j "$(nproc)"

echo
echo "Built: $BUILD_DIR/pingus.wuhb (and pingus.rpx)"
