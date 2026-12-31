#!/usr/bin/env python3
"""Writes annotated listings of both 68000 programs, plus the decrypted binaries.
usage: python3 listing.py <rom-directory> <out-directory>     (needs capstone)
"""
import sys, os, re, collections, struct, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build, names
from capstone import Cs, CS_ARCH_M68K, CS_MODE_M68K_000, CS_MODE_BIG_ENDIAN

HW = [(0x0c0000,0x0d0000,'tile RAM'),(0x0d0000,0x0e0000,'text RAM'),(0x0e0000,0x0e4000,'main multiplier'),
 (0x0e4000,0x0e8000,'main divider'),(0x0e8000,0x0ec000,'main compare/timer/sound'),(0x100000,0x110000,'sprite RAM'),
 (0x110000,0x120000,'sprite swap'),(0x120000,0x130000,'palette'),(0x130000,0x140000,'ADC'),
 (0x140000,0x150000,'I/O chip 0'),(0x150000,0x160000,'I/O chip 1'),(0x160000,0x170000,'I/O control'),
 (0x200000,0x280000,'sub ROM'),(0x280000,0x2a0000,'sub RAM 0'),(0x2a0000,0x2c0000,'sub RAM 1'),
 (0x2e0000,0x2e4000,'sub multiplier'),(0x2e4000,0x2e8000,'sub divider'),(0x2e8000,0x2ec000,'sub compare'),
 (0x2ec000,0x2ee000,'road RAM'),(0x2ee000,0x2f0000,'road control'),(0x2f0000,0x2f4000,'EXCS: link/air drive board')]

def canon(a, sub=False):
    """one name for each byte of memory, whichever mirror the code used"""
    a &= 0xfffff if sub else 0x3fffff
    if sub:
        if 0x80000 <= a < 0xa0000: return 0x280000 | a & 0x3fff
        if 0xa0000 <= a < 0xc0000: return 0x2a0000 | a & 0x3fff
        if a >= 0xe0000: return a + 0x200000
        return a + 0x200000
    if 0x080000 <= a < 0x0a0000: return 0x3f8000 | a & 0x3fff
    if 0x0a0000 <= a < 0x0c0000: return 0x3fc000 | a & 0x3fff
    if 0x280000 <= a < 0x2c0000: return a & ~0x1c000
    return a

def refs(b, a, op, sub=False):
    out = []
    for m in re.finditer(r'(#?)\$([0-9a-f]+)(\.[wl]|\(pc(?:, [^)]*)?\))?', op):
        v = int(m[2], 16); k = m[3]
        if m[1]:
            if len(m[2]) >= 5 and v < 0x400000: out.append(('imm', canon(v, sub)))
            continue
        if k == '.w': out.append(('abs', canon(v if v < 0x8000 else v | 0xffff0000, sub)))
        elif k: out.append(('abs', canon(v, sub)))
    return out

def describe(c, sub):
    if c in names.RAM: return names.RAM[c]
    code = names.SUB if sub else names.CODE
    k = c - 0x200000 if sub and 0x200000 <= c < 0x280000 else c
    if k in code: return code[k][0]
    for lo, hi, n in HW:
        if lo <= c < hi: return n
    return None

def emit(path, title, ins, data, calls, jumps, handlers, orphans, reached, sub, start, end):
    byaddr = {a: (s, v) for (a, s), v in ins.items()}
    code = names.SUB if sub else names.CODE
    out = [title]; a = start; ram = collections.defaultdict(set); prev = False
    while a < end:
        if a in byaddr:
            st, (mn, op, sz, b) = byaddr[a]
            if a in code or a in calls or a in handlers or a in orphans or a in jumps:
                c = sorted(calls.get(a, ())); h = sorted(handlers.get(a, ()))
                if a in code or c or h or a in orphans:
                    out.append('')
                    if a in code: out.append('; === %s  [%s]  %s' % (code[a][0], code[a][1], code[a][2]))
                    if c: out.append('; called from ' + ' '.join('%05X' % x for x in c[:12]) + (' ... %d in all' % len(c) if len(c) > 12 else ''))
                    if h: out.append('; object handler, set at ' + ' '.join('%05X' % x for x in h[:12]))
                    if a in orphans: out.append('; no visible caller')
                out.append('L%05X:' % a)
            cm = []
            for k, r in refs(b, a, op, sub):
                d = describe(r, sub)
                if d and d not in cm: cm.append(d)
                if r >= 0x280000 and k in ('abs', 'imm'): ram[r].add((a, mn, op))
            m = re.match(r'(b\w\w|db\w+|jsr|jmp)', mn)
            if m and not cm:
                t = re.search(r'\$([0-9a-f]+)$', op)
                if t and int(t[1], 16) in code: cm.append(code[int(t[1], 16)][0])
            out.append(('%05X  %-20s  %-9s %-28s%s' % (a, b.hex(), mn, op, ' ; ' + ', '.join(cm) if cm else '')).rstrip())
            a += sz; prev = True
        else:
            if prev: out.append(''); prev = False
            if a in names.DATA and not sub: out.append('; --- data: %s  [%s]' % names.DATA[a])
            n = 2
            while n < 16 and a+n < end and a+n not in byaddr and (sub or a+n not in names.DATA): n += 2
            row = data[a:a+n]
            if row == b'\xff'*16:
                e = a
                while data[e:e+16] == b'\xff'*16 and e+16 <= end: e += 16
                out.append('%05X  FF fill to %05X' % (a, e)); a = max(e, a+16); continue
            out.append('%05X  dc.w %-40s ; %s' % (a, row.hex(' ', 2), ''.join(chr(c) if 32 <= c < 127 else '.' for c in row)))
            a += n
    open(path, 'w').write('\n'.join(out) + '\n')
    return ram

def sub_trace(romdir):
    d = bytearray(0x40000)
    for i, n in ((0, 'epr-12576a.20'), (1, 'epr-12577a.29')): d[i::2] = open(os.path.join(romdir, n), 'rb').read()
    d = bytes(d); md = Cs(CS_ARCH_M68K, CS_MODE_M68K_000 | CS_MODE_BIG_ENDIAN)
    ins = {}; calls = collections.defaultdict(set); jumps = collections.defaultdict(set); ind = {}
    L = lambda a: struct.unpack_from('>I', d, a)[0]
    work = [L(4)] + [L(i*4) for i in range(2, 32)]; orph = set()
    def fill():       # code after reached code that nothing visible calls
        a = 0x30d0
        while a < 0x42b2:
            if (a, 0) in ins: a += ins[(a, 0)][2]; continue
            if d[a:a+2] == b'\x4e\x71': a += 2; continue
            if d[a:a+4] == b'\xfe\xdc\x98\x01':
                while (a, 0) not in ins and a < 0x42b2 and d[a:a+2] != b'\x4e\x71': a += 2
                continue
            if a in ind: a += 2; continue
            return a
    while True:
        if not work:
            a = fill()
            if a is None: break
            orph.add(a); work.append(a)
        a = work.pop()
        if (a, 0) in ins or a >= 0x40000 or a & 1: continue
        i = next(md.disasm(d[a:a+10], a, 1), None)
        if i is None or i.bytes[:2] == b'\xff\xff': ind[a] = 'bad ' + d[a:a+4].hex(); continue
        b = bytes(i.bytes); ins[(a, 0)] = (i.mnemonic, i.op_str, i.size, b); m = i.mnemonic; n = a + i.size
        if m in ('rts', 'rte', 'rtr') or (m == 'stop' and b[2] == 0x27): continue
        o = b[0] << 8 | b[1]
        if o & 0xff80 == 0x4e80:
            mode = o & 0x3f; t = None
            if mode == 0x38: t = struct.unpack('>h', b[2:4])[0] & 0xfffff
            elif mode == 0x39: t = L(a+2)
            elif mode == 0x3a: t = a + 2 + struct.unpack('>h', b[2:4])[0]
            if mode == 0x3b:
                t = a + 2 + (b[3] ^ 128) - 128
                while d[t:t+2] in (b'\x4e\xfa', b'\x60\x00'): jumps[t].add(a); work.append(t); t += 4
            elif t is None: ind[a] = m + ' ' + i.op_str
            else: (calls if o & 0x40 == 0 else jumps)[t].add(a); work.append(t)
            if o & 0x40 == 0: work.append(n)
            continue
        if o >> 12 == 6:
            t = a + 2 + (struct.unpack('>h', b[2:4])[0] if b[1] == 0 else (b[1] ^ 128) - 128)
            (calls if b[0] == 0x61 else jumps)[t].add(a); work.append(t)
            if b[0] != 0x60: work.append(n)
            continue
        if o & 0xf0f8 == 0x50c8: t = a + 2 + struct.unpack('>h', b[2:4])[0]; jumps[t].add(a); work.append(t)
        work.append(n)
    return d, ins, calls, jumps, ind, orph

if __name__ == '__main__':
    romdir, outd = sys.argv[1:3]; os.makedirs(outd, exist_ok=True)
    m = build.analyse(romdir)
    mainram = emit(os.path.join(outd, 'main.asm'), '; Super Monaco GP (World Rev B) main 68000 program, decrypted. Generated by tools/listing.py.',
         m.ins, m.rom, m.calls, m.jumps, m.handlers, set(m.orphans), m.reached, False, 0, 0x40000)
    d, ins, calls, jumps, ind, orph = sub_trace(romdir)
    subram = emit(os.path.join(outd, 'sub.asm'), '; Super Monaco GP second 68000 program (not encrypted). Memory names use the main CPU address.',
         ins, d, calls, jumps, {}, orph, None, True, 0, 0x40000)
    print('main', len(m.ins), 'bad', m.bad, 'sub', len(ins), 'indirect', ind)
    # flat image: decrypted code merged over the data, for other disassemblers and emulators
    flat = bytearray(m.rom)
    for (a, s), v in m.ins.items(): flat[a:a+v[2]] = v[3]
    flat[0:8] = m.op(0)[0:8]
    open(os.path.join(outd, 'main_flat.bin'), 'wb').write(flat)
    print('flat crc %08x' % zlib.crc32(flat))
    # memory use table
    with open(os.path.join(outd, 'ram-xref.txt'), 'w') as f:
        f.write('; every fixed RAM address, with the instructions that touch it (M = main program, S = second program)\n')
        for r in sorted(set(mainram) | set(subram)):
            if r >= 0x2c0000 and r < 0x3f8000 and r not in names.RAM and r < 0x2ec000: pass
            f.write('\n%06X %s\n' % (r, names.RAM.get(r, '')))
            for tag, x in (('M', mainram), ('S', subram)):
                for a, mn, op in sorted(x.get(r, ())): f.write('   %s %05X %s %s\n' % (tag, a, mn, op))
