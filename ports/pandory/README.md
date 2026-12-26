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

### Tests for the drawing thread (run on the PC and under qemu; never on the device)

All read the ROMs in place (`<roms>/*.sfc`); nothing is copied. Test hooks exist only with `PANDORY_TEST` (`S9X_TEST_HASH`, `S9X_TEST_KEYS`,
`S9X_TEST_FRAMES`, `S9X_TEST_DRAW_DELAY_US`).

    make -f host.mk -j8 SAN=none; make -f host.mk -j8 SAN=none DRAWTHREAD=0; make -f host.mk -j8 SAN=thread
    tests/thread_equiv_host.sh <rom> 1500 300      # per-picture checksums: upstream path vs. drawing thread, thread slowed 300 us a job
    tests/thread_tsan.sh <rom>                     # ThreadSanitizer, menu opened/closed with 1+2, normal exit (DELAY=300 slows the thread)
    tests/thread_startstop.sh <rom> 60             # 60 start/stop runs must exit 0; one core (taskset -c 0) must give the same pictures
    make TEST=1; make TEST=1 DRAWTHREAD=0; tests/thread_equiv.sh <rom> 1200   # the real ARM build + the device's SDL under qemu-arm
    make -f host.mk SAN=none MUTANT=1              # S9xDrawSync() disabled: the equivalence and TSan tests must FAIL

ThreadSanitizer cannot see a *stale state* bug (the emulation changes a table after a job was queued, the thread reads it later: the
later hand-over looks like a synchronisation to TSan). Only the picture-checksum comparison with a slowed thread finds those. It found
`brightness_cap` (Chrono Trigger's fade-in, picture 326), fixed by `S9xDrawSync()` in `S9xFixColourBrightness()`.

## Profile-guided build (not yet run for this version)

    sh ports/pandory/pgo.sh /opt/pandorydx /path/SDL-2.0.7/include /path/folder-of-sfc [frames]

Needs `qemu-arm`. Output: `build-pgo/snes9x`. Only the core objects are tuned.
