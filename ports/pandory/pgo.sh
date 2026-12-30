#!/bin/sh
# Profile-guided build of the core: train an instrumented core on games, rebuild with the counts. Output: build-pgo/snes9x
#   sh pgo.sh train                     build-pgo/bench, the core that counts. Run it on the cabinet or under qemu-arm, a few games, 600 frames each:
#                                         GCOV_PREFIX=<folder> GCOV_PREFIX_STRIP=<path parts before apu/> ./bench "<game>.sfc" 600
#   sh pgo.sh use <folder or .tgz>      the release build, with the counters that the training wrote (*.gcda)
# The counters say how often each line of the emulator ran; they hold nothing of a game. They fit only the source they were made from.
# Keep the folder name build-pgo: GCC finds the targets of indirect calls by the object's name, so a build elsewhere loses part of the profile.
set -e
cd "$(dirname "$0")"; J="nice make -j${JOBS:-6}"
# GCC 6 compiles what the training never reached for size. So the counters of the extra chips and of the tile drawing (one routine for each
# kind of colour maths) are left out: those parts are built as usual, and a game nobody trained with is not slower for it.
LEAVE='tile[^/]*|clip|sa1|sa1cpu|c4|c4emu|dsp[1-4]?|obc1|sdd1|sdd1emu|seta[0-9]*|spc7110|srtc|bsx|msu1'
rm -rf build-pgo; mkdir build-pgo
case "$1" in
train) $J PGO=gen bench ;;
use) if [ -d "$2" ]; then cp -r "$2"/. build-pgo/; else tar xzf "$2" -C build-pgo; fi
     find build-pgo -name '*.gcda' | grep -E "/($LEAVE)\.gcda$" | while read -r F; do rm -f "$F"; done
     [ -f build-pgo/cpuops.gcda ] && [ -f build-pgo/apu/bapu/smp/smp.gcda ] || { echo "no counters where they are expected (GCOV_PREFIX_STRIP?)"; exit 1; }
     $J PGO=use ;;
*) sed -n '2,7p' "$0"; exit 2 ;;
esac
