#!/usr/bin/env python3
"""Recursive disassembly of the main program, following FD1094 state changes.
Needs the capstone module. Used by build.py.
"""
import sys, os, struct, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fd1094
from capstone import Cs, CS_ARCH_M68K, CS_MODE_M68K_000, CS_MODE_BIG_ENDIAN

END = {'rts', 'rte', 'rtr'}

class Main:
    def __init__(s, romdir):
        s.rom, s.key = fd1094.load(romdir)
        s.irq = s.key[0]; s.cache = {}
        s.md = Cs(CS_ARCH_M68K, CS_MODE_M68K_000 | CS_MODE_BIG_ENDIAN)
        s.ins = {}            # (addr, state) -> (mnemonic, operands, size, bytes)
        s.exits = collections.defaultdict(set)    # (func, state) -> states at return
        s.waiting = collections.defaultdict(set)  # (func, state) -> {(return addr, caller key)}
        s.calls = collections.defaultdict(set)    # target -> {call sites}
        s.jumps = collections.defaultdict(set)
        s.indirect = {}; s.bad = {}; s.funcs = set(); s.changes = {}
        s.extra = {}          # indirect site -> targets (filled by hand-checked tables)
        s.tables = {}; s.handlers = collections.defaultdict(set)
        s.work = []; s.seen = set()
    def op(s, st):
        if st not in s.cache: s.cache[st] = fd1094.decrypt(s.rom, s.key, st)
        return s.cache[st]
    def dis(s, a, st):
        c = s.op(st)[a:a+10]
        for i in s.md.disasm(c, a, 1): return i
    def w(s, a): return struct.unpack_from('>H', s.rom, a)[0]
    def l(s, a): return struct.unpack_from('>I', s.rom, a)[0]

    def call(s, tgt, st, ret, fk, site):
        k = (tgt, st); s.calls[tgt].add(site)
        s.entry(tgt, st)
        if ret is not None:
            s.waiting[k].add((ret, fk))
            for e in list(s.exits[k]): s.push(ret, e, fk)
    def entry(s, a, st):
        s.funcs.add((a, st)); s.push(a, st, (a, st))
    def push(s, a, st, fk):
        if (a, st, fk) not in s.seen: s.seen.add((a, st, fk)); s.work.append((a, st, fk))
    def leave(s, fk, st):
        if st not in s.exits[fk]:
            s.exits[fk].add(st)
            for ret, caller in list(s.waiting[fk]): s.push(ret, st, caller)

    def stub_table(s, base, st):
        """a run of 'jmp x(pc)' / 'bra.w x' / 'jmp x.l' entries placed right after the dispatch"""
        ts = []; c = s.op(st)
        while base < 0x40000:
            o = c[base] << 8 | c[base+1]
            if o in (0x4efa, 0x6000, 0x4eb9 + 0x40, 0x4ef8): ts.append(base); base += 6 if o == 0x4ef9 else 4
            elif o >> 8 == 0x60 and o & 0xff: ts.append(base); base += 2
            else: break
        return ts or None

    def run(s):
        while s.work:
            a, st, fk = s.work.pop()
            if a & 1 or a >= 0x40000: s.bad[(a, st)] = 'address'; continue
            i = s.dis(a, st)
            if i is None or i.mnemonic in ('dc.w', 'illegal') or i.bytes[:2] == b'\xff\xff':
                s.bad[(a, st)] = s.op(st)[a:a+4].hex(); continue
            s.ins[(a, st)] = (i.mnemonic, i.op_str, i.size, bytes(i.bytes))
            b = bytes(i.bytes); o = b[0] << 8 | b[1]; nxt = a + i.size; m = i.mnemonic
            if o == 0x0c80 and b[4:6] == b'\xff\xff':
                v = b[2] << 8 | b[3]
                ns = {0: v & 0xff, 1: v & 0xff, 2: s.irq}.get(v >> 8)
                if ns is None: s.bad[(a, st)] = 'state %x' % v; continue
                s.changes[(a, st)] = v
                s.push(nxt, ns, fk); continue
            if m == 'stop' and b[2:4] == b'\x27\x00': continue   # halt with interrupts off
            if m in END: s.leave(fk, st) if m != 'rte' else None; continue
            hi = o & 0xffc0
            if hi in (0x4e80, 0x4ec0):       # jsr / jmp
                isj = hi == 0x4e80; mode = o & 0x3f; t = None
                if mode == 0x38: t = struct.unpack('>h', b[2:4])[0] & 0x3fffff
                elif mode == 0x39: t = struct.unpack('>I', b[2:6])[0] & 0x3fffff
                elif mode == 0x3a: t = a + 2 + struct.unpack('>h', b[2:4])[0]
                ts = [t] if t is not None else s.extra.get(a)
                if ts is None and mode == 0x3b: ts = s.stub_table(a + 2 + struct.unpack('b', b[3:4])[0], st)
                if ts and t is None: s.tables[a] = ts
                if ts is None: s.indirect[(a, st)] = m + ' ' + i.op_str; ts = []
                for t in ts:
                    if isj: s.call(t, st, nxt, fk, a)
                    else: s.jumps[t].add(a); s.push(t, st, fk)
                if isj and mode not in (0x38, 0x39, 0x3a) and not ts: s.push(nxt, st, fk)
                continue
            if o >> 12 == 6:
                d = b[1]; t = a + 2 + (struct.unpack('>h', b[2:4])[0] if d == 0 else d - 256 if d > 127 else d)
                c = b[0] & 15
                if c == 1: s.call(t, st, nxt, fk, a); continue
                s.jumps[t].add(a); s.push(t, st, fk)
                if c: s.push(nxt, st, fk)
                continue
            if (o & 0xf0f8) == 0x50c8:
                t = a + 2 + struct.unpack('>h', b[2:4])[0]; s.jumps[t].add(a); s.push(t, st, fk)
            if b[:2] == b'\x2b\x7c' and b[6:8] == b'\x00\x20':   # move.l #handler,$20(a5)
                t = struct.unpack('>I', b[2:6])[0]; s.handlers[t].add(a); s.entry(t, st)
            s.push(nxt, st, fk)
