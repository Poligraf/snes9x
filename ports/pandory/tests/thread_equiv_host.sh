#!/bin/bash
# Same check as thread_equiv.sh, on the PC (fast), with the drawing thread slowed (S9X_TEST_DRAW_DELAY_US per job) so that the
# emulation runs ahead of it the way it does on the device. Compares per-picture checksums of the upstream-path build
# (build-host-none-one) with the threaded build (build-host-none) and, with BIN_THR=<other build>, a mutant or sanitizer build.
# usage: thread_equiv_host.sh <rom> [frames] [delay_us] [runs]   (ROM read in place; output in $OUT, default /tmp/s9x-equiv-host)
ROM=$1; FRAMES=${2:-1500}; DELAY=${3:-300}; RUNS=${4:-1}
HERE=$(cd "$(dirname "$0")/.." && pwd); OUT=${OUT:-/tmp/s9x-equiv-host}
BIN_ONE=${BIN_ONE:-$HERE/build-host-none-one/snes9x}; BIN_THR=${BIN_THR:-$HERE/build-host-none/snes9x}
[ -f "$ROM" ] || { echo "FAIL: no ROM $ROM"; exit 2; }
NAME=$(basename "$ROM" | tr -c 'A-Za-z0-9\n' '_')
KEYS="150:1:1,160:1:0,300:1:1,310:1:0,450:A:1,460:A:0,520:1:1,530:1:0,600:Right:1,700:A:1,710:A:0,800:Right:0,820:Left:1,"
KEYS+="900:B:1,910:B:0,950:Left:0,980:Down:1,1000:A:1,1010:A:0,1040:Down:0,1100:1:1,1110:1:0,1200:Right:1,1250:B:1,1260:B:0"
run() { # <binary> <thread 0|1> <tag>
  local W=$OUT/$NAME.$3; rm -rf "$W"; mkdir -p "$W"; cd "$W" || return 1
  S9X_DRAW_THREAD=$2 S9X_TEST_DRAW_DELAY_US=$DELAY S9X_FRAMESKIP=0 S9X_TEST_FRAMES=$FRAMES S9X_TEST_KEYS="$KEYS" S9X_TEST_HASH=$W/hash.txt \
  SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME=$W timeout 900 "$1" "$ROM" > $W/log.txt 2>&1
  echo $? > $W/exit.txt
}
mkdir -p "$OUT"; run "$BIN_ONE" 0 one; fail=0
N1=$(wc -l < $OUT/$NAME.one/hash.txt)
[ "$N1" -ge $((FRAMES/2)) ] || { echo "FAIL $NAME: reference run drew only $N1 pictures"; exit 1; }
for i in $(seq 1 "$RUNS"); do
  run "$BIN_THR" 1 thr$i
  grep -q "drawing thread: on" $OUT/$NAME.thr$i/log.txt || { echo "FAIL $NAME: thread did not start"; fail=1; continue; }
  if cmp -s $OUT/$NAME.one/hash.txt $OUT/$NAME.thr$i/hash.txt; then echo "OK   $NAME run $i (delay ${DELAY}us): $N1 pictures identical, $(sort -u $OUT/$NAME.one/hash.txt | wc -l) distinct, exit $(cat $OUT/$NAME.thr$i/exit.txt)"
  else
    D=$(diff $OUT/$NAME.one/hash.txt $OUT/$NAME.thr$i/hash.txt | grep -c '^<'); F=$(diff $OUT/$NAME.one/hash.txt $OUT/$NAME.thr$i/hash.txt | grep -m1 '^[0-9]')
    echo "FAIL $NAME run $i (delay ${DELAY}us): $D of $N1 pictures differ (first at picture ${F%%[acd]*}), exit $(cat $OUT/$NAME.thr$i/exit.txt)"; fail=1
  fi
done
exit $fail
