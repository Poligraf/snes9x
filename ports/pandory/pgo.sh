#!/bin/sh
# Profile-guided build: instrument the core, run ROMs under qemu-arm, rebuild with the counts. Output: build-pgo/snes9x
# usage: sh pgo.sh <pandorydx-toolchain> <cxxrt> <SDL-2.0.7/include> <folder of .sfc files to train with> [frames each]
set -e
cd "$(dirname "$0")"
SDK=$1; CXXRT=$2; SDL_INC=$3; ROMS=$(cd "$4" && pwd); FRAMES=${5:-300}
M="make -j$(nproc) PGO=gen TEST=1 SDK=$SDK CXXRT=$CXXRT SDL_INC=$SDL_INC"
rm -rf build-pgo; $M
BIN=$(pwd)/build-pgo/snes9x
W=$(mktemp -d); mkdir "$W/sysroot"; ln -s "$SDK/libraries_from_pandoradx" "$W/sysroot/lib"
find "$ROMS" -name '*.sfc' | sort | W="$W" BIN="$BIN" SDK="$SDK" FRAMES="$FRAMES" xargs -d '\n' -P"$(nproc)" -I{} sh -c '
    d=$(mktemp -d "$W/run.XXXXXX"); cd "$d"
    S9X_FRAMESKIP=0 S9X_TEST_FRAMES=$FRAMES SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=/dev/null \
      timeout 600 qemu-arm -L "$W/sysroot" -E LD_LIBRARY_PATH="$SDK/libraries_from_pandoradx" "$BIN" "$1" >log 2>&1 \
      && echo ok >>"$W/ok" || echo "$1" >>"$W/failed"
' sh {}
echo "trained: $(wc -l < "$W/ok") ok, $(cat "$W/failed" 2>/dev/null | wc -l) failed"; cat "$W/failed" 2>/dev/null || true
rm -rf "$W"
find build-pgo -name '*.o' -delete; rm -f build-pgo/snes9x build-pgo/snes9x.unstripped
make -j"$(nproc)" PGO=use SDK="$SDK" CXXRT="$CXXRT" SDL_INC="$SDL_INC"
