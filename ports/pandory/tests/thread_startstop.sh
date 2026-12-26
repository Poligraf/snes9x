#!/bin/bash
# Shutdown/start races: start the threaded build N times for a few frames each, with the drawing thread slowed and not; every run must
# exit 0 inside 20 s (a hang is a FAIL). Also once pinned to one core (taskset -c 0): same pictures as the single-thread build.
# usage: thread_startstop.sh <rom> [n]     (host build: make -f host.mk SAN=none)
ROM=$1; N=${2:-60}; HERE=$(cd "$(dirname "$0")/.." && pwd); W=$(mktemp -d /tmp/s9x-ss.XXXXXX); cd "$W" || exit 2
BAD=0
for i in $(seq 1 "$N"); do
  DL=0; [ $((i % 2)) = 0 ] && DL=2000
  S9X_DRAW_THREAD=1 S9X_TEST_DRAW_DELAY_US=$DL S9X_FRAMESKIP=0 S9X_TEST_FRAMES=$((5 + i % 40)) SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME=$W \
    timeout 20 "$HERE/build-host-none/snes9x" "$ROM" > log.$i 2>&1; RC=$?
  [ $RC -eq 0 ] || { echo "FAIL start/stop run $i: exit $RC (124 = hang)"; BAD=1; }
done
[ $BAD = 0 ] && echo "OK   $N start/stop runs, all exit 0 (threads joined, no hang)"
S9X_DRAW_THREAD=0 S9X_FRAMESKIP=0 S9X_TEST_FRAMES=400 S9X_TEST_HASH=$W/one.txt SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME=$W "$HERE/build-host-none-one/snes9x" "$ROM" > one.log 2>&1
S9X_DRAW_THREAD=1 S9X_TEST_DRAW_DELAY_US=300 S9X_FRAMESKIP=0 S9X_TEST_FRAMES=400 S9X_TEST_HASH=$W/c0.txt SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME=$W \
  taskset -c 0 timeout 120 "$HERE/build-host-none/snes9x" "$ROM" > c0.log 2>&1
if cmp -s one.txt c0.txt && [ "$(wc -l < c0.txt)" -ge 390 ]; then echo "OK   one core (taskset -c 0): $(wc -l < c0.txt) pictures identical to single-thread, no deadlock"; else echo "FAIL one core: pictures differ or run stuck (see $W)"; BAD=1; fi
[ $BAD = 0 ] && rm -rf "$W"; exit $BAD
