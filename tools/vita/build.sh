#!/usr/bin/env bash
# Configure and build eboot.bin / pingus.vpk for the PS Vita.
# Usage: tools/vita/build.sh [BUILD_DIR] [extra cmake args...]
# Requires the dependencies from tools/vita/build-deps.sh.
set -euo pipefail

: "${VITASDK:=$HOME/vitasdk}"
[[ -d "$VITASDK" ]] || VITASDK=/usr/local/vitasdk
export VITASDK
export PATH="$VITASDK/bin:$PATH"

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${1:-$REPO_DIR/build-vita}"; shift || true
DEPS="${PINGUS_VITA_DEPS:-$REPO_DIR/vita-deps}"

if [[ ! -x "$VITASDK/bin/arm-vita-eabi-gcc" ]]; then
  echo "error: VitaSDK not found in $VITASDK" >&2
  exit 1
fi
if [[ ! -d "$DEPS/lib/cmake/tinycmmc" && ! -d "$DEPS/share/tinycmmc" ]]; then
  echo "error: dependencies not found in $DEPS, run tools/vita/build-deps.sh first" >&2
  exit 1
fi

cmake -S "$REPO_DIR" -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE:-Release}" \
  -DCMAKE_PREFIX_PATH="$DEPS" \
  -Dtinycmmc_DIR="$DEPS/lib/cmake/tinycmmc" \
  -DPKG_CONFIG_EXECUTABLE="$VITASDK/bin/arm-vita-eabi-pkg-config" \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  "$@"
cmake --build "$BUILD_DIR" -j "$(nproc)"

echo
echo "Built: $BUILD_DIR/pingus.vpk"
