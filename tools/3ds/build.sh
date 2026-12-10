#!/usr/bin/env bash
# Configure and build pingus.3dsx.
# Usage: tools/3ds/build.sh [BUILD_DIR] [extra cmake args...]
# Requires the dependencies from tools/3ds/build-deps.sh.
set -euo pipefail

: "${DEVKITPRO:=/opt/devkitpro}"
export DEVKITPRO
export DEVKITARM="${DEVKITARM:-$DEVKITPRO/devkitARM}"

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${1:-$REPO_DIR/build-3ds}"; shift || true
DEPS="${PINGUS_3DS_DEPS:-$REPO_DIR/3ds-deps}"

if [[ ! -x "$DEPS/bin/arm-none-eabi-pkg-config" ]]; then
  echo "error: 3DS dependencies not found in $DEPS, run tools/3ds/build-deps.sh first" >&2
  exit 1
fi

# Apply the 3DS fixes for the git submodules in external/ (idempotent).
for patch_dir in "$REPO_DIR"/mk/3ds/patches/*/; do
  dep="$(basename "$patch_dir")"
  for patch in "$patch_dir"*.patch; do
    [[ -e "$patch" ]] || continue
    if git -C "$REPO_DIR/external/$dep" apply --reverse --check "$patch" 2>/dev/null; then
      continue # already applied
    fi
    echo "Applying $dep/$(basename "$patch")"
    git -C "$REPO_DIR/external/$dep" apply "$patch"
  done
done

cmake -S "$REPO_DIR" -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake" \
  -DCMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE:-Release}" \
  -DCMAKE_PREFIX_PATH="$DEPS" \
  -DPKG_CONFIG_EXECUTABLE="$DEPS/bin/arm-none-eabi-pkg-config" \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  "$@"
cmake --build "$BUILD_DIR" -j "$(nproc)"

echo
echo "Built: $BUILD_DIR/pingus.3dsx"
