#!/usr/bin/env bash
# Build the third-party libraries Pingus needs for the Wii U that devkitPro
# does not package (or that are not installed) into a local prefix (default:
# <repo>/wiiu-deps), so nothing has to be installed into $DEVKITPRO/portlibs.
#
# From devkitPro (dkp-pacman): wut, wiiu-cmake, wiiu-pkg-config, wiiu-sdl2,
# wiiu-sdl2_image, ppc-libpng, ppc-zlib.
# Built here: fmt, glm, libsigc++ 2.x, tinycmmc (CMake modules).
#
# Usage: tools/wiiu/build-deps.sh [PREFIX]

set -euo pipefail

: "${DEVKITPRO:=/opt/devkitpro}"
export DEVKITPRO
export DEVKITPPC="${DEVKITPPC:-$DEVKITPRO/devkitPPC}"

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PREFIX="$(realpath -m "${1:-$REPO_DIR/wiiu-deps}")"
SRC_DIR="$PREFIX/src"
BUILD_DIR="$PREFIX/build"
JOBS="$(nproc)"
TOOLCHAIN="$DEVKITPRO/cmake/WiiU.cmake"

FMT_VERSION=11.1.4
GLM_VERSION=1.0.1
SIGCXX_VERSION=2.12.1

for pkg in wut/include/wut.h portlibs/wiiu/lib/libSDL2.a portlibs/wiiu/lib/libSDL2_image.a \
           portlibs/ppc/lib/libpng16.a portlibs/ppc/lib/libz.a; do
  if [[ ! -e "$DEVKITPRO/$pkg" ]]; then
    echo "error: $DEVKITPRO/$pkg missing, install with:" >&2
    echo "  sudo dkp-pacman -S wut wiiu-dev wiiu-cmake wiiu-pkg-config wiiu-sdl2 wiiu-sdl2_image ppc-libpng ppc-zlib" >&2
    exit 1
  fi
done

mkdir -p "$SRC_DIR" "$BUILD_DIR" "$PREFIX/bin"

# pkg-config wrapper: the one in portlibs resets PKG_CONFIG_LIBDIR to portlibs
# only, so it would never see the libraries installed into $PREFIX.
cat > "$PREFIX/bin/powerpc-eabi-pkg-config" <<EOF
#!/usr/bin/env bash
export PKG_CONFIG_DIR=
export PKG_CONFIG_PATH=
export PKG_CONFIG_SYSROOT_DIR=
export PKG_CONFIG_LIBDIR="$PREFIX/lib/pkgconfig:$PREFIX/share/pkgconfig:\${DEVKITPRO:-$DEVKITPRO}/portlibs/wiiu/lib/pkgconfig:\${DEVKITPRO:-$DEVKITPRO}/portlibs/ppc/lib/pkgconfig"
[[ "\${1:-}" == '--version' ]] && exec pkg-config --version
exec pkg-config --static "\$@"
EOF
chmod +x "$PREFIX/bin/powerpc-eabi-pkg-config"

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
    -DPKG_CONFIG_EXECUTABLE="$PREFIX/bin/powerpc-eabi-pkg-config" \
    -DBUILD_SHARED_LIBS=OFF \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    "$@"
  cmake --build "$BUILD_DIR/$name" -j "$JOBS"
  cmake --install "$BUILD_DIR/$name"
}

fetch fmt       "https://github.com/fmtlib/fmt/archive/refs/tags/$FMT_VERSION.tar.gz"
fetch glm       "https://github.com/g-truc/glm/archive/refs/tags/$GLM_VERSION.tar.gz"
fetch libsigcxx "https://download.gnome.org/sources/libsigc++/${SIGCXX_VERSION%.*}/libsigc++-$SIGCXX_VERSION.tar.xz"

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

# Same minimal CMake build as for the 3DS (the tarball only has autotools/meson).
cp "$REPO_DIR/tools/3ds/sigc++/CMakeLists.txt" "$SRC_DIR/libsigcxx/CMakeLists.txt"
cmake_build libsigcxx

echo
echo "Wii U dependencies installed into: $PREFIX"
