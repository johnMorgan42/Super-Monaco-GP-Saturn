#!/usr/bin/env python3
"""FD1094 opcode decryption, ported to Python from MAME's src/mame/sega/fd1094.cpp
(BSD-3-Clause, copyright Nicola Salmoria, Andreas Naive, Charles MacDonald).

usage: python3 -I fd1094.py <rom-directory> <out-directory> [state-hex ...]
Writes main_data.bin (raw bytes as the CPU reads data) and main_op_XX.bin
(what the CPU sees when it fetches instructions while in state XX).
"""
import sys, os, zlib

def bs(v, *bits):
    r = 0
    for b in bits: r = (r << 1) | (v >> b & 1)
    return r

def masked_tables():
    """Opcodes the chip blanks to FFFF (PC-relative reads). Table 0 = small set, 1 = large set."""
    small = set()
    def add(lst): small.update(lst)
    add([0x013a,0x033a,0x053a,0x073a,0x083a,0x093a,0x0b3a,0x0d3a,0x0f3a])
    for hi in (0x1000, 0x2000, 0x3000):
        for r in range(8):
            b = hi | r << 9
            add([b|0x3a, b|0xba, b|0xfa, b|0x13a, b|0x17a, b|0x1ba])
            if hi != 0x1000: add([b|0x7a])
            if r < 2: add([b|0x1fa])
    add([0x41ba,0x43ba,0x44fa,0x45ba,0x46fa,0x47ba,0x49ba,0x4bba,0x4cba,0x4cfa,0x4dba,0x4fba])
    for hi in (0x8000,0x9000,0xb000,0xc000,0xd000):
        for r in range(8):
            b = hi | r << 9
            add([b|0x3a, b|0x7a, b|0xba, b|0xfa, b|0x1fa])
    return small

SMALL = masked_tables()

def blanked(v, key_F):
    o = v & 0xfffe
    if o in SMALL: return True
    return bool(key_F) and ((o & 0xff80) == 0x4e80 or (o & 0xf0f8) == 0x50c8 or (o & 0xf000) == 0x6000)

# state bit -> (xor for global key 1, 2, 3)
STATE_XOR = [(0x04,0x80,0x80),(0x01,0x10,0x01),(0x80,0x40,0x04),(0x20,0x02,0x20),
             (0x42,0x08,0x00),(0x08,0x00,0x18),(0x10,0x24,0x00),(0x00,0x01,0x42)]

def decrypt_one(address, val, key, state, vector_fetch=False):
    """address is a WORD address."""
    g1, g2, g3 = key[1], key[2], key[3]
    for i, (a, b, c) in enumerate(STATE_XOR):
        if state >> i & 1: g1 ^= a; g2 ^= b; g3 ^= c
    if (address & 0x0ffc) == 0 and address >= 4: mk = key[(address & 0x1fff) | 0x1000]
    else: mk = key[address & 0x1fff]
    key_F = mk >> (7 if address & 0x1000 else 6) & 1
    if vector_fetch:
        if address <= 3: g3 = 0
        if address <= 2: g2 = 0
        if address <= 1: g1 = 0; key_F = 0
    B = lambda v, n: v >> n & 1
    global_xor0, global_xor1, global_swap2 = 1^B(g1,5), 1^B(g1,2), 1^B(g1,0)
    global_swap0a, global_swap0b = 1^B(g2,5), 1^B(g2,2)
    global_swap3, global_swap1, global_swap4 = 1^B(g3,6), 1^B(g3,4), 1^B(g3,2)
    key_0a, key_0b, key_0c = B(mk,0)^B(g3,1), B(mk,0)^B(g1,7), B(mk,0)^B(g1,1)
    key_1a, key_1b = B(mk,1)^B(g2,7), B(mk,1)^B(g1,3)
    key_2a, key_2b = B(mk,2)^B(g3,7), B(mk,2)^B(g1,4)
    key_3a, key_3b = B(mk,3)^B(g2,0), B(mk,3)^B(g3,3)
    key_4a, key_4b = B(mk,4)^B(g2,3), B(mk,4)^B(g3,0)
    key_5a, key_5b = B(mk,5)^B(g3,5), B(mk,5)^B(g1,6)
    key_6a, key_6b = B(mk,6)^B(g2,1), B(mk,6)^B(g2,6)
    key_7a = B(mk,7)^B(g2,4)

    if (val & 0x8000):
        val = bs(val, 15, 9,10,13, 3,12, 0,14, 6, 5, 2,11, 8, 1, 4, 7)
        if (not global_xor1) and (~val & 0x0800): val ^= 0x3002
        if (True) and (~val & 0x0020): val ^= 0x0044
        if (not key_1b) and (~val & 0x0400): val ^= 0x0890
        if (not global_swap2) and (not key_0c): val ^= 0x0308
        val ^= 0x6561
        if (not key_2b): val = bs(val,15,10,13,12,11,14,9,8,7,6,0,4,3,2,1,5)
    if (val & 0x4000):
        val = bs(val, 13,14, 7, 0, 8, 6, 4, 2, 1,15, 3,11,12,10, 5, 9)
        if (not global_xor0) and (val & 0x0010): val ^= 0x0468
        if (not key_3a) and (val & 0x0100): val ^= 0x0081
        if (not key_6a) and (val & 0x0004): val ^= 0x0100
        if (not key_5b) and (not key_0b): val ^= 0x3012
        val ^= 0x3523
        if (not global_swap0b): val = bs(val, 2,14,13,12, 9,10,11, 8, 7, 6, 5, 4, 3,15, 1, 0)
    if (val & 0x2000):
        val = bs(val, 10, 2,13, 7, 8, 0, 3,14, 6,15, 1,11, 9, 4, 5,12)
        if (not key_4a) and (val & 0x0800): val ^= 0x010c
        if (not key_1a) and (val & 0x0080): val ^= 0x1000
        if (not key_7a) and (val & 0x0400): val ^= 0x0a21
        if (not key_4b) and (not key_0a): val ^= 0x0080
        if (not global_swap0a) and (not key_6b): val ^= 0xc000
        val ^= 0x99a5
        if (not key_5b): val = bs(val,15,14,13,12,11, 1, 9, 8, 7,10, 5, 6, 3, 2, 4, 0)
    if (val & 0xe000):
        val = bs(val,15,13,14, 5, 6, 0, 9,10, 4,11, 1, 2,12, 3, 7, 8)
        val ^= 0x17ff
        if (not global_swap4): val = bs(val, 15,14,13, 6,11,10, 9, 5, 7,12, 8, 4, 3, 2, 1, 0)
        if (not global_swap3): val = bs(val, 13,15,14,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)
        if (not global_swap2): val = bs(val, 15,14,13,12,11, 2, 9, 8,10, 6, 5, 4, 3, 0, 1, 7)
        if (not key_3b): val = bs(val, 15,14,13,12,11,10, 4, 8, 7, 6, 5, 9, 1, 2, 3, 0)
        if (not key_2a): val = bs(val, 13,14,15,12,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)
        if (not global_swap1): val = bs(val, 15,14,13,12, 9, 8,11,10, 7, 6, 5, 4, 3, 2, 1, 0)
        if (not key_5a): val = bs(val, 15,14,13,12,11,10, 9, 8, 4, 5, 7, 6, 3, 2, 1, 0)
        if (not global_swap0a): val = bs(val, 15,14,13,12,11,10, 9, 8, 7, 6, 5, 4, 0, 3, 2, 1)
    val = bs(val, 12,15,14,13,11,10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)
    if ((val & 0xb080) == 0x8000): val ^= 0x4000
    if ((val & 0xf000) == 0xc000): val ^= 0x0080
    if ((val & 0xb100) == 0x0000): val ^= 0x4000
    return 0xffff if blanked(val, key_F) else val

def load(romdir):
    def rd(n, crc):
        d = open(os.path.join(romdir, n), 'rb').read()
        assert zlib.crc32(d) == crc, n + ': wrong checksum'
        return d
    hi, lo = rd('epr-12563b.58', 0xbaf1f333), rd('epr-12564b.63', 0xb5191af0)
    key = rd('317-0126a.key', 0x2abc1982)
    rom = bytearray(len(hi)*2); rom[0::2] = hi; rom[1::2] = lo
    return bytes(rom), key

def decrypt(rom, key, state):
    out = bytearray(len(rom))
    for a in range(0, len(rom), 2):
        out[a:a+2] = decrypt_one(a >> 1, rom[a] << 8 | rom[a+1], key, state, a < 8).to_bytes(2, 'big')
    return bytes(out)

if __name__ == '__main__':
    rom, key = load(sys.argv[1]); outd = sys.argv[2]
    os.makedirs(outd, exist_ok=True)
    open(os.path.join(outd, 'main_data.bin'), 'wb').write(rom)
    for s in [int(x, 16) for x in sys.argv[3:]] or [0, key[0]]:
        open(os.path.join(outd, 'main_op_%02X.bin' % s), 'wb').write(decrypt(rom, key, s))
        print('state %02X done' % s)
