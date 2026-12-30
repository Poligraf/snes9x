#!/usr/bin/env python3
"""sample_parts.py BUILD_DIR PROGRAM(unstripped) SAMPLES...: share of time per part of the emulator (sampler.cpp's files; a build that is not position-independent)."""
import bisect, collections, re, subprocess, sys
from pathlib import Path
T = '/opt/pandorydx/existing_toolchain_gcc_6.3.1_linaro/bin/arm-linux-gnueabihf-'
def nm(*a): return subprocess.run([T + 'nm', *a], capture_output=True, text=True).stdout.splitlines()
where = {}
for o in Path(sys.argv[1]).rglob('*.o'):
    for l in nm(str(o)):
        p = l.split()
        if len(p) == 3 and p[1] in 'tTwW': where.setdefault(p[2], o.stem)
syms = sorted((int(p[0], 16) & ~1, p[2]) for p in (l.split() for l in nm(sys.argv[2])) if len(p) == 3 and p[1] in 'tTwW' and not p[2].startswith('$'))
addr = [a for a, _ in syms]
PART = {'cpuexec': '65816', 'cpuops': '65816', 'cpu': '65816', 'getset': '65816', 'sa1': 'SA-1', 'sa1cpu': 'SA-1', 'fxinst': 'SuperFX', 'fxemu': 'SuperFX', 'smp': 'sound CPU', 'smp_state': 'sound CPU',
        'sdsp': 'sound DSP', 'apu': 'sound output', 'gfx': 'drawing', 'tile': 'drawing', 'clip': 'drawing', 'ppu': 'video registers', 'dma': 'DMA', 'libretro': 'front', 'bench': 'front'}
for f in sys.argv[3:]:
    maps, c, n = [], collections.Counter(), 0
    for l in open(f):
        if l[0] == '#':
            m = re.match(r'# ([0-9a-f]+)-([0-9a-f]+) (\S+) ([0-9a-f]+) \S+ \d+\s*(.*)', l)
            if m: maps.append((int(m[1], 16), int(m[2], 16), m[5].strip()))
            continue
        _, pc, lr = l.split(); pc = int(pc, 16); n += 1
        lib = next((x for a, b, x in maps if a <= pc < b), '')
        if '.so' in lib: c['libc (memory copy/clear)'] += 1; continue
        o = where.get(syms[max(0, bisect.bisect_right(addr, pc) - 1)][1], '?')
        c[PART.get(o, 'drawing' if o.startswith('tileimpl') else 'other: ' + o)] += 1
    print(f'{f}: {n} samples'); [print(f'   {100 * k / n:5.1f}%  {p}') for p, k in c.most_common() if k * 200 > n]
