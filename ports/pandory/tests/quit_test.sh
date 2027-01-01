#!/bin/bash
# quit_test.sh: hold Start and press button 4 quits Snes9x with code 0; button 4 alone does not. Host build, a made-up ROM. Then the key is broken on purpose and the test must fail.
cd "$(dirname "$0")/.." || exit 1; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
python3 -I tests/roms/mkcpu.py "$W/a.sfc" > /dev/null || exit 1; make -f host.mk -j8 SAN=none > "$W/log" 2>&1 || { tail "$W/log"; exit 1; }
run() { S=$(date +%s%N); (cd "$W" && HOME=$W SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy S9X_TEST_KEYS="$2" S9X_TEST_FRAMES=900 timeout 40 "$1" "$W/a.sfc" > "$W/out" 2>&1); echo "$? $([ $((($(date +%s%N) - S) / 1000000)) -lt 7000 ] && echo early || echo full)"; }
all() { R=0; is() { [ "$2" = "$3" ] && echo "ok    $1" || { echo "FAIL  $1: $2, expected $3"; R=1; }; }
    is "Start held, button 4: quits" "$(run "$1" "120:1:1,131:D:1,138:D:0,142:1:0")" "0 early"; is "button 4 alone" "$(run "$1" "120:D:1,138:D:0")" "0 full"; is "button 4 held, then Start" "$(run "$1" "120:D:1,131:1:1,142:1:0,150:D:0")" "0 full"; return $R; }
all "$PWD/build-host-none/snes9x" || exit 1
sed 's/sc == SDL_SCANCODE_D && !e.key.repeat && down\[SDL_SCANCODE_1\]/false/' pandory_main.cpp > "$W/m.cpp"; cmp -s "$W/m.cpp" pandory_main.cpp && exit 1
make -f host.mk SAN=none -n -W pandory_main.cpp | grep -E 'pandory_main.cpp|-o build-host-none/snes9x' | sed "s|-c pandory_main.cpp|-I. -c $W/m.cpp|; s|build-host-none/front.o|$W/front.o|g; s|-o build-host-none/snes9x|-o $W/mut|" > "$W/b.sh"; sh "$W/b.sh" > "$W/log" 2>&1 || { tail -5 "$W/log"; exit 1; }
all "$W/mut" > "$W/mres" && { echo "FAIL  the broken build passed"; exit 1; }; grep -q FAIL "$W/mres" && echo "ok    the broken build fails"
