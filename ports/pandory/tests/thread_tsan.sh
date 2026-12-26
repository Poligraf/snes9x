#!/bin/bash
# ThreadSanitizer run of the host build (make -f host.mk SAN=thread): the drawing thread on, a scripted game session including the
# menu opened and closed with 1+2 (cabinet chord), then a normal exit. Any report that is not suppressed fails the run.
# usage: [DELAY=<us per job: slows the drawing thread>] thread_tsan.sh <rom> [frames]    ROM read in place; output in $OUT (default /tmp/s9x-tsan)
ROM=$1; FRAMES=${2:-1500}
HERE=$(cd "$(dirname "$0")/.." && pwd); OUT=${OUT:-/tmp/s9x-tsan}; BIN=${BIN:-$HERE/build-host-thread/snes9x}
NAME=$(basename "$ROM" | tr -c 'A-Za-z0-9\n' '_'); W=$OUT/$NAME; rm -rf "$W"; mkdir -p "$W"; cd "$W" || exit 2
KEYS="150:1:1,160:1:0,300:1:1,310:1:0,450:A:1,460:A:0,520:1:1,530:1:0,600:Right:1,700:A:1,710:A:0,800:Right:0,"
KEYS+="900:1:1,900:2:1,905:1:0,905:2:0,1000:1:1,1000:2:1,1005:1:0,1005:2:0,1100:Right:1,1200:A:1,1210:A:0,1300:B:1,1310:B:0"
S9X_DRAW_THREAD=${DRAW:-1} S9X_TEST_DRAW_DELAY_US=${DELAY:-0} S9X_FRAMESKIP=0 S9X_TEST_FRAMES=$FRAMES S9X_TEST_KEYS="$KEYS" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME=$W \
TSAN_OPTIONS="suppressions=$HERE/tests/tsan.supp halt_on_error=0 exitcode=66" timeout 900 "$BIN" "$ROM" > log.txt 2>&1
RC=$?
R=$(grep -c "WARNING: ThreadSanitizer" log.txt)
SCREENS=$(grep -c "^test: frame .* screen" log.txt)
if [ $RC -eq 0 ] && [ "$R" -eq 0 ] && grep -q "drawing thread: on" log.txt && [ "$SCREENS" -ge 3 ]; then echo "OK   $NAME: exit 0, 0 TSan reports, menu opened and closed ($SCREENS screen changes)"
else echo "FAIL $NAME: exit $RC, $R TSan reports, $SCREENS screen changes (see $W/log.txt)"; exit 1; fi
