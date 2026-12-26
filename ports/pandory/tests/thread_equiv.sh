#!/bin/bash
# Picture-thread equivalence test (playbook 12.14): the same ROM and the same scripted keys, played with the drawing
# thread on and off under qemu-arm with the device's SDL; every drawn picture's checksum must be identical.
# usage: thread_equiv.sh <rom> [frames] [runs]     needs build-test/snes9x and build-test-one/snes9x (make TEST=1 [DRAWTHREAD=0])
# The ROM is read in place; only checksums are written (to $OUT, default /tmp/s9x-equiv).
ROM=$1; FRAMES=${2:-1500}; RUNS=${3:-1}
HERE=$(cd "$(dirname "$0")/.." && pwd); PDX=${PDX:-/opt/pandorydx}; OUT=${OUT:-/tmp/s9x-equiv}
[ -f "$ROM" ] || { echo "FAIL: no ROM $ROM"; exit 2; }
NAME=$(basename "$ROM" | tr -c 'A-Za-z0-9\n' '_')
# Start taps to leave title screens, then walking with jump/fire: cabinet key names (1 = Start, A/B = buttons, arrows)
KEYS="150:1:1,160:1:0,300:1:1,310:1:0,450:A:1,460:A:0,520:1:1,530:1:0,600:Right:1,700:A:1,710:A:0,800:Right:0,820:Left:1,"
KEYS+="900:B:1,910:B:0,950:Left:0,980:Down:1,1000:A:1,1010:A:0,1040:Down:0,1100:1:1,1110:1:0,1200:Right:1,1250:B:1,1260:B:0"
run() { # <mode dir> <draw thread 0|1> <tag>
  local W=$OUT/$NAME.$3; rm -rf "$W"; mkdir -p "$W"; cd "$W" || return 1
  S9X_DRAW_THREAD=$2 S9X_FRAMESKIP=0 S9X_TEST_FRAMES=$FRAMES S9X_TEST_KEYS="$KEYS" S9X_TEST_HASH=$W/hash.txt \
  SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=/dev/null HOME=$W \
  timeout 600 qemu-arm-static -L $PDX/ports/.sysroot -E LD_LIBRARY_PATH=$PDX/libraries_from_pandoradx "$HERE/$1/snes9x" "$ROM" > $W/log.txt 2>&1
  echo $? > $W/exit.txt
}
mkdir -p "$OUT"
run build-test-one 0 one
fail=0
for i in $(seq 1 "$RUNS"); do
  run build-test 1 thr$i
  if ! grep -q "drawing thread: on" $OUT/$NAME.thr$i/log.txt; then echo "FAIL $NAME: thread did not start (see $OUT/$NAME.thr$i/log.txt)"; fail=1; continue; fi
  N1=$(wc -l < $OUT/$NAME.one/hash.txt); N2=$(wc -l < $OUT/$NAME.thr$i/hash.txt)
  if [ "$N1" -lt $((FRAMES/2)) ]; then echo "FAIL $NAME: single-thread run drew only $N1 pictures (exit $(cat $OUT/$NAME.one/exit.txt))"; fail=1; continue; fi
  if cmp -s $OUT/$NAME.one/hash.txt $OUT/$NAME.thr$i/hash.txt; then
    echo "OK   $NAME run $i: $N2 pictures identical, $(sort -u $OUT/$NAME.one/hash.txt | wc -l) distinct, exits $(cat $OUT/$NAME.one/exit.txt)/$(cat $OUT/$NAME.thr$i/exit.txt)"
  else
    D=$(diff <(cat $OUT/$NAME.one/hash.txt) <(cat $OUT/$NAME.thr$i/hash.txt) | grep -c '^<')
    F=$(diff <(cat $OUT/$NAME.one/hash.txt) <(cat $OUT/$NAME.thr$i/hash.txt) | grep -m1 '^[0-9]' )
    echo "FAIL $NAME run $i: $D of $N1 pictures differ (first diff at $F); single $N1 pictures, threaded $N2"; fail=1
  fi
done
exit $fail
