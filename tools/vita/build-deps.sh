#!/usr/bin/env bash
# Install the PS Vita dependencies for Pingus.
#
# From VitaSDK (vdpm): sdl2 sdl2_image sdl2_mixer libpng zlib fmt glm
# libsigc++-2.0 (and their dependencies).
# Into a local prefix (default: <repo>/vita-deps): tinycmmc (CMake modules
# every grumbel/* dependency looks up with find_package()).
#
# Usage: tools/vita/build-deps.sh [PREFIX]
set -euo pipefail

: "${VITASDK:=$HOME/vitasdk}"
[[ -d "$VITASDK" ]] || VITASDK=/usr/local/vitasdk
export VITASDK
export PATH="$VITASDK/bin:$PATH"

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PREFIX="$(realpath -m "${1:-$REPO_DIR/vita-deps}")"

if [[ ! -x "$VITASDK/bin/vdpm" ]]; then
  echo "error: VitaSDK not found in $VITASDK, install it with:" >&2
  echo "  git clone https://github.com/vitasdk/vdpm && VITASDK=\$HOME/vitasdk vdpm/bootstrap-vitasdk.sh" >&2
  exit 1
fi

VDPM_NONINTERACTIVE=1 vdpm install sdl2 sdl2_image sdl2_mixer libpng zlib fmt glm libsigc++-2.0

# Some packages (opus, ...) ship .pc files with /usr/local/vitasdk hard
# coded; point them to this SDK, CMake rejects include dirs that don't exist.
if [[ "$(realpath "$VITASDK")" != /usr/local/vitasdk ]]; then
  for pc in "$VITASDK"/arm-vita-eabi/{lib,share}/pkgconfig/*.pc; do
    [[ -f "$pc" ]] && grep -q /usr/local/vitasdk "$pc" && sed -i "s|/usr/local/vitasdk|$VITASDK|g" "$pc"
  done
fi

if [[ ! -f "$REPO_DIR/external/tinycmmc/CMakeLists.txt" ]]; then
  echo "error: external/tinycmmc missing, run: git submodule update --init --recursive" >&2
  exit 1
fi
cmake -S "$REPO_DIR/external/tinycmmc" -B "$PREFIX/build/tinycmmc" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
  -DCMAKE_INSTALL_PREFIX="$PREFIX"
cmake --build "$PREFIX/build/tinycmmc"
cmake --install "$PREFIX/build/tinycmmc"

echo
echo "PS Vita dependencies installed (VitaSDK: $VITASDK, local prefix: $PREFIX)"
