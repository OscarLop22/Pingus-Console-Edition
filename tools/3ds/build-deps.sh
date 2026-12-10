#!/usr/bin/env bash
# Build the third-party libraries Pingus needs for the Nintendo 3DS into a
# local prefix (default: <repo>/3ds-deps), so nothing has to be installed
# into $DEVKITPRO/portlibs.
#
# devkitPro only ships SDL 1.2 for the 3DS, so SDL2 (which supports the 3DS
# upstream since 2.28) and SDL2_image are built from source here.
#
# Usage: tools/3ds/build-deps.sh [PREFIX]

set -euo pipefail

: "${DEVKITPRO:=/opt/devkitpro}"
export DEVKITPRO
export DEVKITARM="${DEVKITARM:-$DEVKITPRO/devkitARM}"

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PREFIX="$(realpath -m "${1:-$REPO_DIR/3ds-deps}")"
SRC_DIR="$PREFIX/src"
BUILD_DIR="$PREFIX/build"
JOBS="$(nproc)"
TOOLCHAIN="$DEVKITPRO/cmake/3DS.cmake"

SDL2_VERSION=2.32.10
SDL2_IMAGE_VERSION=2.8.8
FMT_VERSION=11.1.4
GLM_VERSION=1.0.1
SIGCXX_VERSION=2.12.1
ZLIB_VERSION=1.3.1
LIBPNG_VERSION=1.6.47
LIBXMP_VERSION=4.6.3

mkdir -p "$SRC_DIR" "$BUILD_DIR" "$PREFIX/bin"

# pkg-config wrapper: the one in portlibs resets PKG_CONFIG_LIBDIR to portlibs
# only, so it would never see the libraries installed into $PREFIX.
cat > "$PREFIX/bin/arm-none-eabi-pkg-config" <<EOF
#!/usr/bin/env bash
export PKG_CONFIG_DIR=
export PKG_CONFIG_PATH=
export PKG_CONFIG_SYSROOT_DIR=
export PKG_CONFIG_LIBDIR="$PREFIX/lib/pkgconfig:$PREFIX/share/pkgconfig:\${DEVKITPRO:-$DEVKITPRO}/portlibs/3ds/lib/pkgconfig:\${DEVKITPRO:-$DEVKITPRO}/portlibs/armv6k/lib/pkgconfig"
[[ "\${1:-}" == '--version' ]] && exec pkg-config --version
exec pkg-config --static "\$@"
EOF
chmod +x "$PREFIX/bin/arm-none-eabi-pkg-config"

fetch() { # name url
  local name="$1" url="$2" archive="$SRC_DIR/${2##*/}"
  if [[ ! -d "$SRC_DIR/$name" ]]; then
    [[ -f "$archive" ]] || curl -fL --retry 3 -o "$archive" "$url"
    mkdir -p "$SRC_DIR/$name"
    tar -xf "$archive" -C "$SRC_DIR/$name" --strip-components=1
  fi
}

cmake_build() { # name [cmake args...]
  local name="$1"; shift
  echo "==> Building $name"
  cmake -S "$SRC_DIR/$name" -B "$BUILD_DIR/$name" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$PREFIX" \
    -DCMAKE_PREFIX_PATH="$PREFIX" \
    -DPKG_CONFIG_EXECUTABLE="$PREFIX/bin/arm-none-eabi-pkg-config" \
    -DBUILD_SHARED_LIBS=OFF \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    "$@"
  cmake --build "$BUILD_DIR/$name" -j "$JOBS"
  cmake --install "$BUILD_DIR/$name"
}

fetch zlib       "https://github.com/madler/zlib/releases/download/v$ZLIB_VERSION/zlib-$ZLIB_VERSION.tar.gz"
fetch libpng     "https://download.sourceforge.net/libpng/libpng-$LIBPNG_VERSION.tar.xz"
fetch SDL2       "https://github.com/libsdl-org/SDL/releases/download/release-$SDL2_VERSION/SDL2-$SDL2_VERSION.tar.gz"
fetch SDL2_image "https://github.com/libsdl-org/SDL_image/releases/download/release-$SDL2_IMAGE_VERSION/SDL2_image-$SDL2_IMAGE_VERSION.tar.gz"
fetch fmt        "https://github.com/fmtlib/fmt/archive/refs/tags/$FMT_VERSION.tar.gz"
fetch glm        "https://github.com/g-truc/glm/archive/refs/tags/$GLM_VERSION.tar.gz"
fetch libxmp-lite "https://github.com/libxmp/libxmp/releases/download/libxmp-$LIBXMP_VERSION/libxmp-lite-$LIBXMP_VERSION.tar.gz"
fetch libsigcxx  "https://download.gnome.org/sources/libsigc++/${SIGCXX_VERSION%.*}/libsigc++-$SIGCXX_VERSION.tar.xz"

cmake_build zlib -DZLIB_BUILD_EXAMPLES=OFF
# zlib always builds a shared target too; the 3DS has no shared libraries.
rm -f "$PREFIX"/lib/libz.so*

cmake_build libpng -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_TESTS=OFF -DPNG_TOOLS=OFF \
  -DPNG_HARDWARE_OPTIMIZATIONS=OFF -DZLIB_ROOT="$PREFIX"

# Nintendo3DS is not "UNIX" for CMake, so zlib/libpng pick Windows-like
# archive names that do not match their own .pc files (-lz, -lpng16).
cp -f "$PREFIX/lib/libzlibstatic.a" "$PREFIX/lib/libz.a"
cp -f "$PREFIX/lib/liblibpng16_static.a" "$PREFIX/lib/libpng16.a"

cmake_build SDL2 -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF

# stb_image backend for PNG/JPG: no extra dependencies needed.
cmake_build SDL2_image -DSDL2IMAGE_SAMPLES=OFF -DSDL2IMAGE_TESTS=OFF \
  -DSDL2IMAGE_VENDORED=OFF -DSDL2IMAGE_BACKEND_STB=ON -DSDL2IMAGE_DEPS_SHARED=OFF \
  -DSDL2IMAGE_AVIF=OFF -DSDL2IMAGE_JXL=OFF -DSDL2IMAGE_TIF=OFF -DSDL2IMAGE_WEBP=OFF

# Tracker module player (IT/S3M/XM/MOD) for the music; Pingus only has modules.
cmake_build libxmp-lite -DBUILD_STATIC=ON -DBUILD_SHARED=OFF

cmake_build fmt -DFMT_DOC=OFF -DFMT_TEST=OFF -DFMT_INSTALL=ON

cmake_build glm -DGLM_BUILD_TESTS=OFF -DGLM_BUILD_INSTALL=ON -DGLM_BUILD_LIBRARY=OFF

# tinycmmc is only CMake modules, but every grumbel/* dependency looks it up
# with find_package(), so install the pinned submodule copy into the prefix.
if [[ -f "$REPO_DIR/external/tinycmmc/CMakeLists.txt" ]]; then
  rm -rf "$SRC_DIR/tinycmmc"
  cp -r "$REPO_DIR/external/tinycmmc" "$SRC_DIR/tinycmmc"
  cmake_build tinycmmc
else
  echo "warning: external/tinycmmc missing, run: git submodule update --init --recursive" >&2
fi

cp "$REPO_DIR/tools/3ds/sigc++/CMakeLists.txt" "$SRC_DIR/libsigcxx/CMakeLists.txt"
cmake_build libsigcxx

echo
echo "3DS dependencies installed into: $PREFIX"
