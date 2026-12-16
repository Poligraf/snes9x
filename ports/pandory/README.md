# Pandory DX port of Snes9x

`pandory_main.cpp` is an SDL2 front end with the libretro core linked in. `start_filter.h` handles Start and the 1+2 chord.

Build (needs `arm-linux-gnueabihf-g++` 13, the pandorydx-toolchain, SDL 2.0.7 headers, GCC 13.3 sources once):

    sh ports/pandory/cxxrt.sh /path/pandorydx-toolchain /path/gcc-13.3.0 /path/cxxrt
    make -C ports/pandory -j4 SDK=/path/pandorydx-toolchain CXXRT=/path/cxxrt SDL_INC=/path/SDL-2.0.7/include

Output: `ports/pandory/build/snes9x`. `TEST=1` builds `build-test/` with key injection and screenshots
(`S9X_TEST_KEYS`, `S9X_TEST_SHOT`, `S9X_TEST_FRAMES`). Unit test: `g++ tests/start_test.cpp && ./a.out`.
Switches: `S9X_PROFILE=1`, `S9X_FRAMESKIP=0|1`, `S9X_RENDER_THREAD=0`, `S9X_DRAW_THREAD=0`.

## Drawing on a second core

`drawthread.cpp` runs `RenderScreen` on its own thread. Each job carries copies of PPU, the needed parts of IPPU and
$2100-$213F; VRAM, the tile cache, colour maps and sprite lists are shared and guarded by `S9xDrawSync()`. Core changes
are under `PANDORY_DRAW_THREAD`; `make DRAWTHREAD=0` builds without them. `TEST=1` plus `S9X_TEST_HASH=file` writes one
checksum per frame to compare the two.

## Profile-guided build (what is released)

    sh ports/pandory/pgo.sh /path/pandorydx-toolchain /path/cxxrt /path/SDL-2.0.7/include /path/folder-of-sfc [frames]

Needs `qemu-arm`. Output: `build-pgo/snes9x`. Only the core objects are tuned. To rebuild from saved counts, unpack the
`.gcda` files into `ports/pandory/build-pgo/` and `make PGO=use`. `pgo_shim.c` is linked into the training binary only.
