"""Makes the disc, step by step. build.py calls this on a computer and web/worker.js in the browser, so both do the same.
Everything that comes from the arcade game is made here from the player's ROMs, in the folder it is run in: rom/ and gen/ next to src/."""
import contextlib, hashlib, io, json, os, runpy, struct, subprocess, sys, traceback, zlib

HERE = os.path.dirname(os.path.abspath(__file__)); RECIPE = json.load(open(f"{HERE}/recipe.json")); PAGE = sys.platform == "emscripten"


def script(path, *args):
    """python3 PATH ARGS. In the page there are no processes, so it runs in this one"""
    folder, name = os.path.split(f"{HERE}/{path}"); os.environ["SMGP_ROM"] = os.path.abspath("rom"); args = [os.path.abspath(a) if "/" in a or a in ("rom", "gen") else a for a in args]
    if not PAGE:
        r = subprocess.run([sys.executable, name, *args], cwd=folder, capture_output=True, text=True)
        if r.returncode: raise RuntimeError(f"{path}\n{r.stdout[-500:]}\n{r.stderr[-2500:]}")
        return r.stdout
    argv, where, paths, had, out = sys.argv, os.getcwd(), list(sys.path), set(sys.modules), io.StringIO(); os.chdir(folder); sys.path.insert(0, folder); sys.argv = [name, *args]
    try:
        with contextlib.redirect_stdout(out): runpy.run_path(name, run_name="__main__")
    except SystemExit as e:
        if e.code: raise RuntimeError(f"{path}: {e.code}")
    except BaseException: raise RuntimeError(f"{path}\n{out.getvalue()[-500:]}\n{traceback.format_exc()[-2500:]}") from None
    finally:
        os.chdir(where); sys.argv = argv; sys.path[:] = paths
        for m in set(sys.modules) - had:                    # they read sys.argv when they are loaded
            if (getattr(sys.modules[m], "__file__", None) or "").startswith(folder): del sys.modules[m]
    return out.getvalue()


def read(p): return open(p, "rb").read()
def write(p, b): open(p, "wb").write(b)


def roms(found):
    """The ROM files under their names, and both processors' programs put together from their two halves"""
    os.makedirs("rom", exist_ok=True); os.makedirs("gen", exist_ok=True)
    for n, b in found.items(): write(f"rom/{n}", b)
    for out, a, b in (("m.raw", "epr-12563b.58", "epr-12564b.63"), ("s.raw", "epr-12576a.20", "epr-12577a.29")):
        d = bytearray(2 * len(found[a])); d[0::2] = found[a]; d[1::2] = found[b]; write(f"rom/{out}", d)


def code():
    """The arcade's three programs in C: the main one, decrypted first, the second processor's, and the sound processor's"""
    script("translate/listing.py", "rom", "gen"); write("rom/m.code", read("gen/main_flat.bin"))
    script("translate/m68k2c.py", "gen/main.asm", "gen/player.c"); script("translate/m68k2c.py", "gen/sub.asm", "gen/sub.c", "sub")
    script("translate/z80c.py", "gen/snd.c")


def data():
    """The arcade's pictures, tables and sound in the form the Saturn program reads"""
    os.makedirs("gen/first", exist_ok=True)
    script("convert/decode_tracks.py", "rom", "gen"); script("convert/pack7.py", "rom", "gen", "gen/first"); script("convert/addsnd.py", "rom", "gen/first", "gen")
    for n in ("rec", "pie"): write(f"gen/{n}.bin", read(f"gen/first/{n}.bin"))
    s = "\t.section .rodata\n" + "".join(f'\t.align 2\n\t.global _d_{k}\n_d_{k}:\t.incbin "gen/{f}.bin"\n' for k, f in (("rec", "rec"), ("pie", "pie"), ("snd", "snd68")))
    write("gen/data.s", (s + "\t.global _d_snd_end\n_d_snd_end:\n").encode())


def flat(name, b):
    """What objcopy -O binary does: the linked program without the linker's own notes"""
    at, n, size = struct.unpack_from(">I", b, 28)[0], struct.unpack_from(">H", b, 44)[0], struct.unpack_from(">H", b, 42)[0]; parts = []
    for i in range(n):
        kind, off, _, where, length = struct.unpack_from(">5I", b, at + i * size)
        if kind == 1 and length: parts.append((where, b[off:off + length]))
    first = min(p for p, _ in parts); out = bytearray(max(p + len(d) for p, d in parts) - first)
    for p, d in parts: out[p - first:p - first + len(d)] = d
    write(name, bytes(out))


def boot(blobs, size):
    """The boot header: what the disc is, then the standard start-up code of every Saturn disc, from libyaul"""
    h = RECIPE["header"]; f = lambda s, n: s.encode().ljust(n)[:n]
    ip = f("SEGA SEGASATURN", 16) + f(h["maker"], 16) + f(h["product"], 10) + f(h["version"], 6) + f(h["date"], 8) + f("CD-1/1", 8) + f(h["areas"], 10) + f("", 6) + f(h["pads"], 16) + f(h["title"], 112) + bytes(16)
    blob = b"".join(blobs[n] for n in ("sys_sec", "sys_arej", "sys_aret", "sys_areu", "sys_aree", "sys_init")); go = struct.pack(">HHHHI", 0xD101, 0x6112, 0x412B, 0x0009, 0x060020F0)
    total = 0x100 + len(blob) + len(go) + 256; assert len(ip) == 0xE0 and len(blob) % 4 == 0
    return (ip + struct.pack(">8I", total, 0x06002000, 0, 0x06001000, 0x06004000, size, 0, 0) + blob + go).ljust(0x8000, b"\0")


def image(blobs):
    """The disc as an ISO image: 2048 bytes a sector"""
    h = RECIPE["header"]; main = read("gen/main.bin"); text = h["text"].encode()
    if len(main) > RECIPE["limit"]: raise RuntimeError(f"the program is too long: {len(main)} bytes")
    files = [("0.BIN", main.ljust(524288, b"\0")), ("ABS.TXT", text), ("BIB.TXT", text), ("CPY.TXT", text), ("DATA.BIN", read("gen/DATA.BIN"))]; at, places = 33, {}
    for n, b in files: places[n] = at; at += (len(b) + 2047) // 2048
    end = at + 150; both = lambda v, n: v.to_bytes(n, "little") + v.to_bytes(n, "big"); y, mo, d, hh, mi, ss = (int(x) for x in RECIPE["made"].replace("-", " ").replace(":", " ").split())
    def record(name, lba, size, folder=0):
        b = both(lba, 4) + both(size, 4) + bytes((y - 1900, mo, d, hh, mi, ss, 0, 2 if folder else 0, 0, 0)) + both(1, 2) + bytes([len(name)]) + name; b += bytes(len(name) + 1 & 1)
        return bytes([len(b) + 2, 0]) + b
    root = record(b"\0", 18, 2048, 1); s = {i: b"" for i in range(16, 21)}; pad = lambda t, n: t.encode().ljust(n)
    long = f"{y:04}{mo:02}{d:02}{hh:02}{mi:02}{ss:02}00".encode() + b"\0"; none = b"0" * 16 + b"\0"
    s[16] = (b"\1CD001\1\0" + pad("SEGA SEGASATURN", 32) + pad(h["label"], 32) + bytes(8) + both(end, 4) + bytes(32) + both(1, 2) + both(1, 2) + both(2048, 2) + both(10, 4)
             + struct.pack("<II", 19, 0) + struct.pack(">II", 20, 0) + root + pad("", 256) + pad(TOOL, 128) + pad("", 128) + pad("CPY_TXT", 37) + pad("ABS_TXT", 37) + pad("BIB_TXT", 37) + long + long + none + none + b"\1\0" + b" " * 512)
    s[17] = b"\xffCD001\1"; s[18] = root + record(b"\1", 18, 2048, 1) + b"".join(record(f"{n};1".encode(), places[n], len(b)) for n, b in files)
    s[19] = struct.pack("<BBIHH", 1, 0, 18, 1, 0); s[20] = struct.pack(">BBIHH", 1, 0, 18, 1, 0)
    out = bytearray(h["sectors"] * 2048); out[:0x8000] = boot(blobs, 0x80000)
    for i, b in s.items(): out[i * 2048:i * 2048 + len(b)] = b
    for n, b in files: out[places[n] * 2048:places[n] * 2048 + len(b)] = b
    mark = b"SMGPLBA!"; assert out.count(mark) == 1; i = out.index(mark) + 8; out[i:i + 4] = places["DATA.BIN"].to_bytes(4, "big")      # the program is told where its data starts
    return bytes(out)


TOOL = "XORRISO-1.5.6 2023.06.07.180001, LIBISOBURN-1.5.6, LIBISOFS-1.5.6, LIBBURN-1.5.6"      # the disc before the web page was made with it


def raw(iso):
    """The same disc with whole sectors of 2352 bytes, as a .bin has them: header, data, checksum and the two layers of correction"""
    import numpy as np
    n = len(iso) // 2048; S = np.zeros((n, 2352), np.uint8); S[:, 1:11] = 255; f = np.arange(n) + 150; bcd = lambda v: (v // 10 * 16 + v % 10).astype(np.uint8)
    S[:, 12], S[:, 13], S[:, 14], S[:, 15] = bcd(f // 4500), bcd(f // 75 % 60), bcd(f % 75), 1; S[:, 16:2064] = np.frombuffer(iso, np.uint8).reshape(n, 2048)
    t = np.arange(256, dtype=np.uint32)
    for _ in range(8): t = t >> 1 ^ (t & 1) * np.uint32(0xD8018001)
    e = np.zeros(n, np.uint32)
    for i in range(2064): e = e >> 8 ^ t[(e ^ S[:, i]) & 255]
    for i in range(4): S[:, 2064 + i] = e >> 8 * i & 255
    v = np.arange(256); up = (v << 1 ^ np.where(v & 128, 0x11D, 0)).astype(np.uint8); down = np.zeros(256, np.uint8); down[v ^ up] = v
    for major, minor, mult, inc, at in ((86, 24, 2, 86, 2076), (52, 43, 86, 88, 2248)):
        k = (np.arange(major) >> 1) * mult + (np.arange(major) & 1); a = np.zeros((n, major), np.uint8); b = a.copy()
        for _ in range(minor): c = S[:, 12 + k]; k = (k + inc) % (major * minor); a = up[a ^ c]; b ^= c
        a = down[up[a] ^ b]; S[:, at:at + major] = a; S[:, at + major:at + 2 * major] = a ^ b
    return S.tobytes()


def disc(blobs):
    """{file name: contents}, and whether the result is the one that was tested"""
    iso = image(blobs); name = RECIPE["file"]; sums = {"program": hashlib.sha256(read("gen/main.bin")).hexdigest(), "disc": hashlib.sha256(iso).hexdigest()}
    return {f"{name}.bin": raw(iso), f"{name}.cue": f'FILE "{name}.bin" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n'.encode()}, iso, sums


def zipped(files):
    """Both files at the top, with no folder: a Saroo does not look in folders inside a folder"""
    import zipfile
    out = io.BytesIO(); when = tuple(int(x) for x in RECIPE["made"].replace("-", " ").replace(":", " ").split())
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for n, b in files.items(): i = zipfile.ZipInfo(n, when); i.compress_type = zipfile.ZIP_DEFLATED; z.writestr(i, b)
    return out.getvalue()
