#!/bin/sh
# The timer test, then two mutants of timing.cpp that must fail it.
cd "$(dirname "$0")" || exit 1; T=../../../apu/bapu/smp/timing.cpp; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
sed 's/const unsigned lap = .*/const unsigned lap = target ? target : 255;/' $T > $W/m1.cpp; sed 's/if(periods < first)/if(periods <= first)/' $T > $W/m2.cpp
cmp -s $T $W/m1.cpp || cmp -s $T $W/m2.cpp && { echo "FAIL: a mutant did not change the code"; exit 1; }
b() { g++ -std=gnu++14 -O2 -DTIMING="\"$1\"" smp_timer_test.cpp -o $W/$2 && $W/$2 > $W/$2.txt; }
b "$(realpath $T)" real & b $W/m1.cpp m1 & b $W/m2.cpp m2 & wait
cat $W/real.txt; grep -q ^OK $W/real.txt || exit 1
for m in m1 m2; do grep -q ^FAIL $W/$m.txt && echo "mutant $m fails, as it must" || { echo "FAIL: mutant $m passed"; exit 1; }; done
