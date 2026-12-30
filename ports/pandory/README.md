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

## Speed-ups in the core (`PANDORY_FAST_CORE`, on by default; `make FASTCORE=0` builds without)

All three give the same picture, sound and save state as the original code, frame for frame.

* `cpuexec.cpp`: the dozen checks before each 65816 instruction are one test of "is anything pending".
* `apu/bapu/smp`: the sound CPU's three timers were stepped on every clock. A game can only notice them through $F1 and $FA-$FF, so
  the clocks are counted and the timers brought up to date there (and for save states).
* `gfx.cpp`: the two depth buffers (490 KB) were cleared at the start of each picture. Now only the lines about to be drawn are, on the
  drawing thread.

A 65816 dynarec was looked at and not done: on the device the 65816 is 16-31 % of the emulation time (about 2 ms of a 16.6 ms frame),
the rest is sound, drawing and, in some games, the SuperFX. Generated code would also have to keep snes9x's event timing (by estimate, roughly every
eight instructions). `snesrecomp` is an offline translator for one game at a time with its own runtime and timing, so its output does not fit here.

### Measuring and comparing

    make bench SAMPLER=1; make bench SAMPLER=1 FASTCORE=0      # build-sample/bench, build-sample-oldcore/bench: the core without SDL
    S9X_BENCH_THREAD=1 ./bench "<game>.sfc" 600 200            # ms a frame, with the drawing thread as in the game (no screen, no sound)
    S9X_BENCH_HASH=<file> ./bench "<game>.sfc" 700             # checksums of picture, sound and machine state: two builds must write the same file
    S9X_SAMPLE=<file> ./bench ...; python3 tests/samples.py <bench> <file> <addr2line>; python3 tests/sample_parts.py <build folder> <bench> <file>
    python3 tests/roms/mkirq.py irqtest.sfc                    # our own test ROM: masked and pending interrupts, NMI, WAI, layers, sprites, colour maths
    sh tests/smp_timer_test.sh                                 # the timers against the original code, and two mutants that must fail

## Profile-guided build (what the release uses)

    sh pgo.sh train                      # then run build-pgo/bench on a few games on the device, see the head of pgo.sh
    sh pgo.sh use <counters.tgz>         # build-pgo/snes9x

The counters (`*.gcda`) fit only the source they were made from: train again after changing the core. They are not in the repository.
