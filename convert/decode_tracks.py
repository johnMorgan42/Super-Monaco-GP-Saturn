#!/usr/bin/env python3
"""Decode the Super Monaco GP (World Rev B) circuits from the second 68000 program.

Usage: python3 -I decode_tracks.py <folder with the unpacked smgp ROM files> <output folder>
Writes circuit_short.csv, circuit_long.csv (one row per segment) and clusters.csv (scenery groups).
"""
import csv, os, struct, sys
src, out = sys.argv[1:3]
even = open(os.path.join(src, "epr-12576a.20"), "rb").read()
odd = open(os.path.join(src, "epr-12577a.29"), "rb").read()
rom = bytearray(len(even) * 2); rom[0::2] = even; rom[1::2] = odd
u16 = lambda a: struct.unpack_from(">H", rom, a)[0]
s16 = lambda a: struct.unpack_from(">h", rom, a)[0]
u32 = lambda a: struct.unpack_from(">I", rom, a)[0]
s8 = lambda a: struct.unpack_from(">b", rom, a)[0]

used = set()
for name, desc in (("short", 0x30BC), ("long", 0x30AC)):
    head, objs, step, dots = (u32(desc + 4 * i) & 0xFFFFF for i in range(4))
    n = u16(head)
    x = z = y = 0
    with open(os.path.join(out, f"circuit_{name}.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow("segment x_right z_forward y_down heading dx dz dy cluster mirrored map_word".split())
        for i in range(n):
            dx, dz, dy = (s8(step + 3 * i + k) for k in range(3))
            c = u16(objs + 4 + 2 * i); used.add(c & 0x7FFF)
            w.writerow([i, x, z, y, u16(head + 2 + 2 * i), dx, dz, dy, f"{c & 0x7FFF:04x}", c >> 15,
                        f"{u16(dots + 2 * (i // 32)):04x}" if i % 32 == 0 else ""])
            x += dx; z += dz; y += dy
    assert (x, y, z) == (0, 0, 0), "circuit does not close"
    print(name, n, "segments, closes exactly")
with open(os.path.join(out, "clusters.csv"), "w", newline="") as f:
    w = csv.writer(f)
    w.writerow("cluster item size_shift type attributes sprite_or_table side_offset_x4 height".split())
    for a in sorted(used):
        for k in range(u16(a) // 4):
            q = a + 2 + 10 * k
            w.writerow([f"{a:04x}", k, s8(q), rom[q + 1], f"{u16(q+2):04x}", f"{u16(q+4):04x}", s16(q + 6), s16(q + 8)])
