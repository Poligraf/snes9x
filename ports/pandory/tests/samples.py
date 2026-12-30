#!/usr/bin/env python3
"""samples.py PROGRAM(unstripped) SAMPLES [addr2line]: time per function and thread, from sampler.cpp's file."""
import collections, re, subprocess, sys
prog, path = sys.argv[1:3]; tool = sys.argv[3] if len(sys.argv) > 3 else 'addr2line'
maps, hits = [], []
for l in open(path):
    if l.startswith('# '):
        m = re.match(r'# ([0-9a-f]+)-([0-9a-f]+) (\S+) ([0-9a-f]+) \S+ \d+\s*(.*)', l)
        if m: maps.append((int(m[1], 16), int(m[2], 16), int(m[4], 16), m[5].strip()))
    else: t, pc, lr = l.split(); hits.append((int(t), int(pc, 16)))
name = prog.rsplit('/', 1)[-1].replace('.unstripped', ''); mine = [m for m in maps if m[3].rsplit('/', 1)[-1].startswith(name)]   # (a copy may have a longer name)
head = subprocess.run(['readelf', '-lW', prog], capture_output=True, text=True).stdout
pie = 'file type is DYN' in head; base = min(m[0] for m in mine) if pie and mine else 0
inside = lambda pc: any(a <= pc < b for a, b, _, _ in mine)
where = {}
own = sorted({pc for _, pc in hits if inside(pc)})
out = subprocess.run([tool, '-f', '-C', '-e', prog], input='\n'.join(hex(p - base) for p in own), capture_output=True, text=True).stdout.splitlines()
for p, f in zip(own, out[::2]): where[p] = re.sub(r'\(.*', '', f)
def label(pc):
    if pc in where: return re.sub(r'l8c_\w+', 'translated main code', re.sub(r'.*::i\d+_\w+', 'translated sound code', where[pc]))
    for a, b, _, n in maps:
        if a <= pc < b: return '[' + (n.rsplit('/', 1)[-1] or 'anonymous') + ']'
    return '?'
threads = collections.Counter(t for t, _ in hits); total = len(hits)
for t, n in threads.most_common():
    if n * 100 < total: continue
    print(f'thread {t}: {n} samples, {100 * n / total:.1f}%')
    for f, k in collections.Counter(label(pc) for u, pc in hits if u == t).most_common(16): print(f'   {100 * k / n:5.1f}%  {f}')
