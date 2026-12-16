# Pandory DX port of Snes9x

`pandory_main.cpp` is an SDL2 front end with the libretro core linked in. `start_filter.h` handles Start and the 1+2 chord.
Built with Linaro GCC 6.3.1 from the toolchain (the default for every port), against the device's own SDL 2.0.7.

## Build

    make -C ports/pandory -j4 SDK=/opt/pandorydx SDL_INC=/opt/pandorydx/ports/.cache/sdl207/include

`SDK` defaults to `/opt/pandorydx`, `SDL_INC` to the SDL 2.0.7 headers in the toolchain's `.cache`, `ZLIB_INC` (default
`/usr/include`) to the folder that has `zlib.h` (headers only: the device's `libz.so.1` is linked).
Output: `ports/pandory/build/snes9x` (stripped). Checks passed on this PC: clean rebuild, all SDL imports present in the
device's `libSDL2-2.0.so.0.7.0`, Cortex-A7 VFPv4 NEON, `NEEDED` only device libraries, max GLIBC_2.17, no `libstdc++` needed.

`TEST=1` builds `build-test/` with key injection and state prints (`S9X_TEST_KEYS`, `S9X_TEST_FRAMES`, `S9X_TEST_SHOT`).
Unit test: `g++ tests/start_test.cpp && ./a.out`.
Switches: `S9X_PROFILE=1`, `S9X_FRAMESKIP=0|1`, `S9X_RENDER_THREAD=0`, `S9X_DRAW_THREAD=0`.

`bml.cpp` has a small C++14 stand-in for the few `std::string_view` calls it made (GCC 6.3 has no string_view); its
behaviour is the same.

## Cabinet buttons (as in the patch)

| Cabinet key | Player 1 | Player 2 |
|---|---|---|
| Arrows / PageUp, PageDown, Home, End | Up, Down, Left, Right | same |
| A, B, C, D, E, F | SNES Y, B, A, X, L, R | K, L, M, N, O, P |
| 1 / 2 | Start (P1 Start also menu on 1+2) | Start |
| I / 9 | Select | Select |

Menu: buttons 1 or 3 (A or C) choose, button 2 (B) goes back, 1+2 opens and closes it, and the menu has a Quit item. `controls.ini` overrides the keys.

## Drawing on a second core

`drawthread.cpp` runs `RenderScreen` on its own thread. Each job carries copies of PPU, the needed parts of IPPU and
$2100-$213F; VRAM, the tile cache, colour maps and sprite lists are shared and guarded by `S9xDrawSync()`. Core changes
are under `PANDORY_DRAW_THREAD`; `make DRAWTHREAD=0` builds without them. The picture thread takes the GL context once at
start (not released between frames). This has not been run on the device yet: a file named `nothread` next to the
binary turns it off.

## Profile-guided build (not yet run for this version)

    sh ports/pandory/pgo.sh /opt/pandorydx /path/SDL-2.0.7/include /path/folder-of-sfc [frames]

Needs `qemu-arm`. Output: `build-pgo/snes9x`. Only the core objects are tuned.
