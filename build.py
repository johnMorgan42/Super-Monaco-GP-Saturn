#!/usr/bin/env python3
"""Builds the disc on Linux from your own ROM set: python3 build.py smgp.zip [--work DIR] [--out DIR]
Needs: apt install gcc-sh-elf gcc-m68k-linux-gnu python3-numpy, and pip install capstone z80. The web page needs none of this."""
import argparse, hashlib, os, subprocess, sys, urllib.request
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import builder, romset
BLOBS = "https://raw.githubusercontent.com/yaul-org/libyaul/e509124d99ac36bda2ea4149b817cecd19068277/libyaul/ip/blobs"
SUMS = {"sys_sec": "316019692b31281100ff78848f43115768dc42b7", "sys_arej": "7623666efbf7d361b4fabde9814259551f10a768", "sys_aret": "1b36e8adb032618c608491904d4d1ec903125e80",
        "sys_areu": "34a2b70e4dd7e5616f24ae8ef0fd70227c8b28c1", "sys_aree": "f0a0951a32c83b0d9f2e7a5ae96c3bf97de637a7", "sys_init": "385768e091339f55e120dff5f79e545d67b77321"}


def tool(*a, cwd=None):
    r = subprocess.run(a, capture_output=True, text=True, cwd=cwd)
    if r.returncode: sys.exit(f"{' '.join(a)}\n{r.stderr[-3000:]}")
    return r.stdout.strip()


def compile(p):
    x = {"sh": "sh-elf-", "m68k": "m68k-linux-gnu-"}[p["cpu"]]; flags = builder.RECIPE[p["cpu"]].split(); asm = ["-big", "--isa=sh2"] if p["cpu"] == "sh" else ["-mcpu=68000"]
    def one(q):
        src, more = q if isinstance(q, list) else (q, None); o = f"{os.path.splitext(os.path.basename(src))[0]}.o"
        tool(f"{x}as", *asm, "-o", f"gen/{o}", src) if more is None else tool(f"{x}gcc", *flags, *more.split(), "-c", src, "-o", f"gen/{o}"); return o
    with ThreadPoolExecutor() as e: parts = list(e.map(one, p["parts"]))
    lib = tool(f"{x}gcc", *(["-m2", "-mb"] if p["cpu"] == "sh" else ["-m68000"]), "-print-libgcc-file-name"); tool(f"{x}ld", "-T", f"../{p['script']}", "-o", "out.elf", *parts, lib, cwd="gen"); builder.flat(p["out"], builder.read("gen/out.elf"))


a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
a.add_argument("roms", nargs="+"); a.add_argument("--work", default="work"); a.add_argument("--out", default="disc"); a = a.parse_args()
found, missing, wrong = romset.look([(os.path.basename(p), open(p, "rb").read()) for p in a.roms])
if missing: sys.exit("\n".join(wrong))
out = os.path.abspath(a.out); os.makedirs(out, exist_ok=True); os.makedirs(a.work, exist_ok=True); os.chdir(a.work)
if not os.path.exists("src"): os.symlink(f"{HERE}/src", "src")
builder.roms(found)
with ThreadPoolExecutor() as e: [f.result() for f in (e.submit(builder.code), e.submit(builder.data))]
for p in builder.RECIPE["programs"]: compile(p)
blobs = {}
for n, s in SUMS.items():
    blobs[n] = urllib.request.urlopen(f"{BLOBS}/{n}.bin").read(); assert hashlib.sha1(blobs[n]).hexdigest() == s, n
files, iso, sums = builder.disc(blobs)
for n, b in files.items(): open(f"{out}/{n}", "wb").write(b)
open("gen/disc.iso", "wb").write(iso); print(sums); print("The disc is in", out)
