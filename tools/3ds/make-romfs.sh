#!/usr/bin/env bash
# Pingus - Nintendo 3DS RomFS staging
#
# Stages data/ for the 3dsx RomFS together with pre-converted textures
# (.n3t, next to each PNG): decoding, downscaling and swizzling PNGs is most
# of the loading time on the Old 3DS; with a .n3t the game only copies the
# texture into memory (src/engine/display/n3ds/n3ds_texture_encode.hpp is
# the encoder, shared by the game and tools/3ds/n3t_convert.cpp).
#
# Usage: make-romfs.sh DATA_DIR ROMFS_DIR WORK_DIR STAMP STB_DIR
#
# Incremental: only changed images are converted again, and STAMP is only
# touched when the staged RomFS changed (so the 3dsx is only repacked then).
# Deleted files in data/ are only noticed when WORK_DIR is removed.

set -euo pipefail

DATA_DIR="$(realpath "$1")"
ROMFS_DIR="$(realpath -m "$2")"
WORK_DIR="$(realpath -m "$3")"
STAMP="$(realpath -m "$4")"
STB_DIR="$(realpath "$5")"

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TOOL_SRC="$REPO_DIR/tools/3ds/n3t_convert.cpp"
ENCODER="$REPO_DIR/src/engine/display/n3ds/n3ds_texture_encode.hpp"
TOOL="$WORK_DIR/n3t_convert"
N3T_DIR="$WORK_DIR/n3t"
JOBS="$(nproc 2>/dev/null || echo 4)"
HOST_CXX="${HOST_CXX:-c++}"

mkdir -p "$WORK_DIR" "$N3T_DIR"

if [[ ! -f "$STB_DIR/stb_image.h" ]]; then
  echo "make-romfs: stb_image.h not found in $STB_DIR (run tools/3ds/build-deps.sh)" >&2
  exit 1
fi

# The converter runs on the build machine.
if [[ ! -x "$TOOL" || "$TOOL_SRC" -nt "$TOOL" || "$ENCODER" -nt "$TOOL" ]]; then
  echo "make-romfs: building n3t_convert"
  "$HOST_CXX" -O2 -std=c++17 -I"$STB_DIR" -I"$REPO_DIR/src" "$TOOL_SRC" -o "$TOOL"
fi

# Images loaded as sprites get a .n3t. Ground pieces and fonts are read as
# CPU surfaces (blitted into the level, glyphs cut out), they always need
# the PNG, so converting them would only waste RomFS space.
export TOOL N3T_DIR
cd "$DATA_DIR"
find images -name '*.png' \
     -not -path 'images/groundpieces/*' \
     -not -path 'images/fonts/*' -print0 |
  xargs -0 -r -P "$JOBS" -n 32 bash -c '
    failed=0
    for f in "$@"; do
      out="$N3T_DIR/$f.n3t"
      if [[ -f "$out" && "$out" -nt "$f" && "$out" -nt "$TOOL" ]]; then
        continue
      fi
      mkdir -p "$(dirname "$out")"
      flags=--no-shrink
      # the story pictures are shown enlarged (2x) on the 3DS top screen
      case "$f" in
        images/story/*) flags="--no-shrink --full" ;;
      esac
      "$TOOL" $flags "$f" "$out" || failed=1
    done
    exit $failed
  ' _ || echo "make-romfs: warning: some images could not be converted, the game decodes those at runtime" >&2

# Restage only when something is newer than the last staging.
if [[ -f "$STAMP" && -d "$ROMFS_DIR/data" ]] &&
   [[ -z "$(find "$DATA_DIR" "$N3T_DIR" -newer "$STAMP" -print -quit)" ]]; then
  exit 0
fi

echo "make-romfs: staging $ROMFS_DIR"
STAGING="$ROMFS_DIR/data"
mkdir -p "$ROMFS_DIR"
if [[ -d "$STAGING" ]]; then
  # only ever delete the staging copy inside ROMFS_DIR
  case "$STAGING" in
    */romfs/data) rm -rf -- "$STAGING" ;;
    *) echo "make-romfs: refusing to delete unexpected path $STAGING" >&2; exit 1 ;;
  esac
fi

# Hard links instead of copies when possible (same filesystem).
cp -al "$DATA_DIR" "$STAGING" 2>/dev/null || cp -a "$DATA_DIR" "$STAGING"
cp -al "$N3T_DIR/." "$STAGING/" 2>/dev/null || cp -a "$N3T_DIR/." "$STAGING/"

touch "$STAMP"
echo "make-romfs: $(du -sh "$STAGING" | cut -f1) staged ($(find "$N3T_DIR" -name '*.n3t' | wc -l) pre-converted textures)"
