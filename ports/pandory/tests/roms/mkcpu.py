#!/usr/bin/env python3
"""mkcpu.py OUT.sfc: a LoROM of our own (no game data): a loop shaped like a game's object update, screen off, sound CPU idle.
What the emulator spends on it is the 65816 interpreter and little else. Counts finished passes at $7E:0010 (32 bit)."""
import sys
code = bytearray(); labels = {}; fix = []
def b(*v): code.extend(x & 255 for x in v)
def w(op, v): b(op, v, v >> 8)
def lab(n): labels[n] = len(code)
def br(op, n): fix.append((len(code) + 1, n, 'r')); b(op, 0)
def ab(op, n): fix.append((len(code) + 1, n, 'a')); b(op, 0, 0)
lab('reset')
b(0x78, 0x18, 0xFB)                       # SEI CLC XCE
b(0xC2, 0x38); w(0xA2, 0x1FFF); b(0x9A)   # REP #$38, LDX #$1FFF, TXS
b(0xE2, 0x20, 0xA9, 0x8F); w(0x8D, 0x2100); w(0x9C, 0x4200); b(0xC2, 0x20)  # screen off, no interrupts
w(0xA9, 0); b(0x5B); b(0x85, 0x10, 0x85, 0x12)
w(0xA9, 0x8000); b(0x85, 0x20); w(0xA9, 0x0000); b(0x85, 0x22)              # [$20] = ROM pointer 00:8000
w(0xA2, 0x003E); lab('fill'); b(0x8A); w(0x9D, 0x0400); w(0x9D, 0x0440); w(0x9D, 0x0480); b(0xCA, 0xCA); br(0x10, 'fill')
lab('main')
w(0xA2, 0x003E)
lab('obj')
w(0xBD, 0x0480); br(0xF0, 'skip')         # LDA state,X / BEQ
w(0xBD, 0x0400); b(0x18); w(0x7D, 0x0440); w(0x9D, 0x0400)   # position += speed
w(0xC9, 0x0100); br(0x90, 'in'); b(0x38); w(0xE9, 0x0100); w(0x9D, 0x0400)
lab('in')
ab(0x20, 'sub')                           # JSR
lab('skip')
b(0xCA, 0xCA); br(0x10, 'obj')
b(0xE6, 0x10); br(0xD0, 'main'); b(0xE6, 0x12); br(0x80, 'main')
lab('sub')                                # 8-bit work, stack, long indirect read, table look-up
b(0x08, 0xDA, 0xE2, 0x20)                 # PHP PHX SEP #$20
b(0xA5, 0x30, 0x29, 0x1F, 0xAA)           # LDA $30 AND #$1F TAX   (X is 16 bit: high byte from B, kept 0..)
w(0xBD, 0x0500); b(0x1A); w(0x9D, 0x0500) # table[x]++
b(0xA4, 0x30, 0xB7, 0x20, 0x45, 0x31, 0x85, 0x31)            # LDY $30, LDA [$20],Y, EOR $31, STA $31
b(0xE6, 0x30, 0xC2, 0x20)                 # INC $30 REP #$20
b(0xA5, 0x32, 0x0A, 0x65, 0x30, 0x85, 0x32)                  # LDA $32 ASL ADC $30 STA $32
b(0xFA, 0x28, 0x60)                       # PLX PLP RTS
lab('irq'); b(0x40)
for at, n, k in fix:
    if k == 'r': d = labels[n] - (at + 1); assert -128 <= d < 128; code[at] = d & 255
    else: v = 0x8000 + labels[n]; code[at] = v & 255; code[at + 1] = v >> 8
rom = bytearray(b'\xEA' * 0x8000); rom[:len(code)] = code
rom[0x7FC0:0x7FD5] = b'PANDORY CPU BENCH    '; rom[0x7FD5:0x7FDC] = bytes([0x20, 0, 5, 0, 1, 0x33, 0])
for v in range(0x7FE4, 0x8000, 2): rom[v:v + 2] = (0x8000 + labels['irq']).to_bytes(2, 'little')
rom[0x7FFC:0x7FFE] = (0x8000 + labels['reset']).to_bytes(2, 'little')
rom[0x7FDC:0x7FE0] = b'\xff\xff\0\0'; s = sum(rom) & 0xFFFF; rom[0x7FDC:0x7FE0] = bytes([~s & 255, ~s >> 8 & 255, s & 255, s >> 8])
open(sys.argv[1], 'wb').write(rom); print(len(code), {k: hex(0x8000 + v) for k, v in labels.items()})
