"""What the page adds to builder.py: stand-ins for the modules a browser lacks, and the calls that worker.js makes."""
import json, os, sys, types
import js
from pyodide.ffi import to_js
sys.path.insert(0, "/repo"); os.makedirs("/work", exist_ok=True); os.chdir("/work")
if not os.path.exists("src"): os.symlink("/repo/src", "src")


class Pool:                                                 # there are no processes here: one after the other
    def __init__(self, *_): pass
    def __enter__(self): return self
    def __exit__(self, *_): pass
    def map(self, f, l, chunksize=1): return [f(x) for x in l]
    def map_async(self, f, l, chunksize=1): r = self.map(f, l); return types.SimpleNamespace(get=lambda: r)


class Cs:                                                   # capstone, as far as the listings use it
    def __init__(self, *_): pass
    def disasm(self, b, at, count=1):
        n, _, rest = js.dis68(to_js(bytes(b)), at).partition("\t")
        if n: name, _, ops = rest.partition("\t"); yield types.SimpleNamespace(size=int(n), mnemonic=name, op_str=ops, bytes=bytes(b[:int(n)]))


class Z80Machine:
    def _disasm(self, b): n, _, t = js.disz80(to_js(bytes(b).ljust(6, b"\0"))).partition("\t"); return t, int(n)


sys.modules["multiprocessing"] = types.SimpleNamespace(Pool=Pool)
sys.modules["capstone"] = types.SimpleNamespace(Cs=Cs, CS_ARCH_M68K=0, CS_MODE_M68K_000=0, CS_MODE_BIG_ENDIAN=0)
sys.modules["z80"] = types.SimpleNamespace(Z80Machine=Z80Machine)
# lz2.py tries match lengths in the order of a Python set, which decides between equally good ones: hand that order over
js.lz2_order(to_js([q for l in range(400) for q in (list({l, min(l, 17), max(3, l - 1), max(3, l - 2), 3}) + [0] * 6)[:6]]))
slow = open("/repo/convert/lz2.py").read(); open("/repo/convert/lz2.py", "w").write(slow + "\nimport js as _js\nfrom pyodide.ffi import to_js as _to\ndef lz2(d): return _js.lz2(_to(bytes(d))).to_bytes()\n")
import builder, romset


def look(folder):
    """Which of the ROMs are among the files in this folder"""
    found, missing, wrong = romset.look([(n, builder.read(f"{folder}/{n}")) for n in sorted(os.listdir(folder))])
    if not missing: builder.roms(found)
    return json.dumps({"missing": missing, "wrong": wrong})


def disc(folder):
    """The .bin, the .cue and both in a zip, into /work/out"""
    files, _, sums = builder.disc({n[:-4]: builder.read(f"{folder}/{n}") for n in os.listdir(folder)}); os.makedirs("out", exist_ok=True)
    for n, b in files.items(): builder.write(f"out/{n}", b)
    builder.write(f"out/{builder.RECIPE['file']}.zip", builder.zipped(files)); return json.dumps(sums)
