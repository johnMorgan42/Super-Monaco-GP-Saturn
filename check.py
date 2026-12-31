#!/usr/bin/env python3
"""Run before every push: python3 check.py smgp.zip [word ...]
Looks through every file that git would publish for pieces of the arcade game (any 12 bytes in a row that are also in its ROMs, as they are, decrypted,
or as the Saturn disc holds them), for files that the builder makes, and for the words given (names, addresses, links that should stay private)."""
import gzip, io, os, re, subprocess, sys, tempfile, zipfile
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); N = 12
import romset
MADE = re.compile(r"(^|/)(player\.c|sub\.c|snd\.c|main\.asm|sub\.asm|main_flat\.bin|DATA\.BIN|0\.BIN|data\.[hs]|rec\.bin|pie\.bin|snd68\.bin|.*\.(iso|cue|zip|rom|key|asm|mp3|mp4|jpe?g))$", re.I)

with open(sys.argv[1], "rb") as f: found, missing, wrong = romset.look([("smgp.zip", f.read())])
if missing: sys.exit("\n".join(wrong))
blobs = list(found.values())
with tempfile.TemporaryDirectory() as d:                    # the interleaved and the decrypted programs
    import builder
    os.chdir(d); builder.roms(found); blobs += [builder.read("rom/m.raw"), builder.read("rom/s.raw")]
    try: builder.script("translate/listing.py", "rom", "gen"); blobs.append(builder.read("gen/main_flat.bin"))
    except RuntimeError as e: print("The decrypted program was not looked for:", str(e).splitlines()[-1])
known = set()
for b in blobs:
    for i in range(0, len(b) - N, N):                       # every N-th place here, every place in the files
        w = b[i:i + N]
        if len(set(w)) > 7 and sum((y - x) % 256 == 1 for x, y in zip(w, w[1:])) < 7: known.add(w)       # not plain counting, which many programs hold
files = subprocess.run(["git", "ls-files", "-co", "--exclude-standard"], cwd=HERE, capture_output=True, text=True).stdout.split("\n")[:-1]; bad = 0
for f in files:
    if f.startswith("web/pyodide/"): continue                # Pyodide's own files, unchanged from its release
    raw = open(f"{HERE}/{f}", "rb").read(); parts = [raw]
    if MADE.search(f): print("made by the builder, or a game file:", f); bad += 1
    if raw[:2] == b"\x1f\x8b": parts = [gzip.decompress(raw)]
    elif raw[:2] == b"PK": z = zipfile.ZipFile(io.BytesIO(raw)); parts = [z.read(i) for i in z.infolist()]
    for b in parts:
        hits = [i for i in range(len(b) - N) if b[i:i + N] in known]
        if hits: print(f"like the arcade's ROMs: {f}, {len(hits)} places, the first at {hits[0]}: {b[hits[0]:hits[0] + N].hex(' ')}"); bad += 1
        # bytes written out as text, 0x12,0x34 or 12 34
        if len(b) < 3e6 and b"\0" not in b[:4000]:
            t = b.decode("utf-8", "replace"); h = bytes(int(x, 16) for x in re.findall(r"(?:0x|\\x)([0-9a-fA-F]{2})\b", t)); hits = [i for i in range(len(h) - N) if h[i:i + N] in known]
            if hits: print(f"numbers like the arcade's ROMs: {f}, {len(hits)} places"); bad += 1
        for w in sys.argv[2:]:
            if w.lower().encode() in b.lower(): print(f"the word {w!r}: {f}"); bad += 1
print(f"{len(files)} files looked through.", "Nothing found." if not bad else f"{bad} things to look at."); sys.exit(bool(bad))
