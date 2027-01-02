#!/bin/bash
# quit_test.sh: hold Start and press button 4 quits Snes9x with code 0; button 4 alone does not. Host build, a made-up ROM. Then the key is broken on purpose and the test must fail.
cd "$(dirname "$0")/.." || exit 1; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
python3 -I tests/roms/mkcpu.py "$W/a.sfc" > /dev/null || exit 1; make -f host.mk -j8 SAN=none > "$W/log" 2>&1 || { tail "$W/log"; exit 1; }
# a case ends at frame 420 (7 s) by itself; the quits come before frame 200
run() { S=$(date +%s%N); D=$(mktemp -d -p "$W"); (cd "$D" && HOME=$D SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy S9X_TEST_KEYS="$2" S9X_TEST_FRAMES=420 timeout 40 "$1" "$W/a.sfc" > out 2>&1); echo "$? $([ $((($(date +%s%N) - S) / 1000000)) -lt 5500 ] && echo early || echo full)"; }
# all PROGRAM: every case at the same time
all() { G=$1; L=$(mktemp -d -p "$W"); I=10; is() { I=$((I + 1)); { O=$(run "$G" "$2"); [ "$O" = "$3" ] && echo "ok    $1" || echo "FAIL  $1: $O, expected $3"; } > "$L/$I" & }
    is "Start held, button 4: quits" "120:1:1,131:D:1,138:D:0,142:1:0" "0 early"; is "button 4 alone" "120:D:1,138:D:0" "0 full"; is "button 4 held, then Start" "120:D:1,131:1:1,142:1:0,150:D:0" "0 full"
    is "Select held, button 4: quits" "120:I:1,131:D:1,138:D:0,142:I:0" "0 early"; is "player 2: the same" "120:9:1,131:N:1,138:N:0,142:9:0" "0 early"; is "button 4 held, then Select" "120:D:1,131:I:1,142:I:0,150:D:0" "0 full"
    for k in "I 1" "1 I" "9 2" "2 9"; do set -- $k; is "$1 + $2: the menu (its Quit is one up)" "120:$1:1,123:$2:1,140:$2:0,141:$1:0,160:UP:1,163:UP:0,180:A:1,183:A:0" "0 early"
        is "$1 + $2 again: closed (up and button 1 do nothing)" "120:$1:1,123:$2:1,140:$2:0,141:$1:0,160:$1:1,163:$2:1,180:$2:0,181:$1:0,200:UP:1,203:UP:0,220:A:1,223:A:0" "0 full"; done
    wait; cat "$L"/*; [ "$(cat "$L"/* | wc -l)" = 14 ] && ! grep -q FAIL "$L"/*; }
all "$PWD/build-host-none/snes9x" || exit 1
# Broken on purpose: no Start + button 4, no Select + button 4, no Select + Start. Each must fail.
broken() { M=$W/$1; mkdir "$M"; sed "$2" pandory_main.cpp > "$M/m.cpp"; cmp -s "$M/m.cpp" pandory_main.cpp && { echo "FAIL  $1 changed nothing"; return 1; }
    make -f host.mk SAN=none -n -W pandory_main.cpp | grep -E 'pandory_main.cpp|-o build-host-none/snes9x' | sed "s|-c pandory_main.cpp|-I. -c $M/m.cpp|; s|build-host-none/front.o|$M/front.o|g; s|-o build-host-none/snes9x|-o $M/mut|" > "$M/b.sh"; sh "$M/b.sh" > "$M/log" 2>&1 || { tail -5 "$M/log"; return 1; }
    (W=$M; cp "$M/../a.sfc" "$M"; all "$M/mut" > "$M/res") && { echo "FAIL  the broken build passed: $1"; return 1; }; grep -q FAIL "$M/res" && echo "ok    broken build fails: $1, $(grep -m1 FAIL "$M/res")"; }
R=0; broken start_quit 's/(down\[SDL_SCANCODE_1\] || down\[SDL_SCANCODE_I\])) ||/down[SDL_SCANCODE_I]) ||/' || R=1
broken select_quit 's/(down\[SDL_SCANCODE_1\] || down\[SDL_SCANCODE_I\])) ||/down[SDL_SCANCODE_1]) ||/' || R=1
broken select_menu 's/const bool sel_start = .*;/const bool sel_start = false;/; s/two || down\[SDL_SCANCODE_I\] :/two :/' || R=1
exit $R
