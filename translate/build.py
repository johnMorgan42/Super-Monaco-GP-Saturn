#!/usr/bin/env python3
"""Seeds the tracer, then fills in code that nothing visible jumps to ("orphans")."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from trace import Main

MARK = b'\xfe\xdc\x98\x01'      # marker words the original build puts before each data block

def analyse(romdir):
    m = Main(romdir); st = 0xec
    m.entry(0x99de, 0)                                   # reset vector
    for v in (0x7a34, 0x7a8a, 0x7b1e, 0x400, 0x406): m.entry(v, m.irq)   # interrupt vectors
    m.run()
    # object templates listed at C63C: a handler address sits at offset 20h of each
    m.objects = []
    for i in range(m.w(0xc63c)):
        t = m.l(0xc63e + 4*i); h = m.l(t + 0x20)
        if not (0x7a00 <= h < 0x1c000 and h % 2 == 0): h = 0    # slot starts empty
        m.objects.append((t, h))
        if h: m.handlers[h].add(0xc63e + 4*i); m.entry(h, st)
    # opponent handler tables, read by 119DA/11B9A and 1266A
    for a in list(range(0x13f68, 0x13fc0, 4)) + list(range(0x13ce4, 0x13d04, 4)):
        h = m.l(a)
        if 0x11c00 <= h < 0x13c00: m.handlers[h].add(a); m.entry(h, st)
    m.run()
    m.reached = set(m.ins)
    m.orphans = []
    # code in a gap directly after reached code, unless a data marker or padding starts there
    for _ in range(200):
        cov = coverage(m); new = False
        a = 0x7a34
        while a < 0x1c000:
            if cov[a]: a += 2; continue
            e = a
            while e < 0x1c000 and not cov[e]: e += 2
            mk = m.rom.find(MARK, a, e)
            end = mk if mk >= 0 else e
            s = 0x74 if a < 0x8070 else st
            p = a
            while p < end and m.op(s)[p:p+2] == b'\x4e\x71': p += 2
            if p < end and m.rom[p:p+2] != b'\xff\xff' and (p, s) not in m.bad and (p, s) not in m.ins and p not in m.orphans:
                m.orphans.append(p); m.entry(p, s); m.run(); new = True; break
            a = e
        if not new: break
    return m

def coverage(m):
    cov = bytearray(len(m.rom) + 16)
    for (a, s), v in m.ins.items():
        for k in range(v[2]): cov[a+k] = 1
    return cov

if __name__ == '__main__':
    m = analyse(sys.argv[1]); cov = coverage(m)
    print('reached', len(m.reached), 'total', len(m.ins), 'bytes', sum(cov))
    print('orphans', len(m.orphans), [hex(x) for x in m.orphans]); print('bad', {(hex(a),s):v for (a,s),v in m.bad.items()}); print('indirect', m.indirect)
    from collections import Counter
    print(Counter('%02X' % s for _, s in m.ins))
    a = 0x400
    while a < 0x40000:
        if cov[a]: a += 2; continue
        e = a
        while e < 0x40000 and not cov[e]: e += 2
        print('gap %05X-%05X %5d %s' % (a, e, e-a, m.rom[a:a+12].hex(' ', 2))); a = e
    # overlap check
    ov = [(hex(a), hex(a+k)) for (a, s), v in m.ins.items() for k in range(2, v[2], 2) if any((a+k, t) in m.ins for t in (0xec, 0x74))]
    print('overlapping', ov[:20])
