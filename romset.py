"""Finds the ROMs of Super Monaco GP (World, Rev B) among any files, by what is in them and never by their names. Zips are looked into, also one inside another."""
import io, os, re, zipfile, zlib

# what the port is made from: checksum -> name in MAME's set "smgp"
NEEDED = {0xBAF1F333: "epr-12563b.58", 0xB5191AF0: "epr-12564b.63", 0x2ABC1982: "317-0126a.key", 0x2C9599C1: "epr-12576a.20", 0xABF9A50B: "epr-12577a.29",
          0x5851E614: "epr-12429.154", 0x05E00134: "epr-12430.153", 0x35572F4A: "epr-12431.152", 0x16EC5F0A: "epr-12436.17",
          0xA1C7E712: "mpr-12437.11", 0x6573D46B: "mpr-12438.12", 0x13BF6DE5: "mpr-12439.13",
          0x14BF2A15: "mpr-12425.90", 0x28B60DC0: "mpr-12426.94", 0x0A367928: "mpr-12427.98", 0xEFA80AD5: "mpr-12428.102",
          0x25F46140: "mpr-12421.91", 0xCB51C8F6: "mpr-12422.95", 0x0BE9818E: "mpr-12423.99", 0x0CE00DFC: "mpr-12424.103",
          0xA806EABF: "mpr-12417.92", 0xED1A0F2B: "mpr-12418.96", 0xCE4568CB: "mpr-12419.100", 0x679442EB: "mpr-12420.104",
          0xA867812F: "epr-12609.93", 0x53B99417: "epr-12610.97", 0xBD5C6AB0: "epr-12611.101", 0xAC86E890: "epr-12612.105"}
# in the set, but not used by the port: the second sound board, the link board, the motor board
SPARE = {0x80453597, 0x5020788A, 0x2AFE648B}
# the main program of the other versions, to be able to say which one it is
OTHERS = {}
for name, sums in {"World, Rev A (smgp6)": (0x2E64B10E, 0x5BABA3E7), "World, the first version (smgp5)": (0x6D7325AE, 0xADFBF921, 0x4D917996),
                   "US, Rev C (smgpu)": (0xA5B0F3FE, 0x799E55F4), "US, Rev B (smgpu1)": (0x80A32655, 0xD525F2A8), "US, Rev A (smgpu2)": (0xE505EB89, 0xC3AF4215),
                   "Japan, Rev B (smgpj)": (0xC1A29DB1, 0x97199EB1), "Japan, Rev A (smgpja)": (0x22517672, 0xA46B5D13),
                   "World, Rev B, decrypted (smgpd)": (0xAF30E3CD, 0xEB7CADFE), "World, Rev A, decrypted (smgp6d)": (0x3BA5A1F0, 0x05CE14E9), "World, decrypted (smgp5d)": (0x6C7F0549, 0xC2B3A219),
                   "US, Rev C, decrypted (smgpud)": (0x7053E379, 0xDB848E75), "US, Rev B, decrypted (smgpu1d)": (0x554036D2, 0x773F2929), "US, Rev A, decrypted (smgpu2d)": (0x30E6FB0E, 0x61B59994),
                   "Japan, Rev B, decrypted (smgpjd)": (0x1C46C4DE, 0xAE8A4942)}.items():
    for c in sums: OTHERS[c] = name
MOST = 8 << 20


def unpack(name, b, deep=2):
    """[(name, contents)] and what went wrong"""
    if b[:4] in (b"7z\xbc\xaf", b"Rar!"): return [], [f"{name} is packed as {'7z' if b[:1] == b'7' else 'RAR'}, which cannot be opened here. Please unpack it and add the files in it, or a zip of them."]
    if b[:2] == b"\x1f\x8b": return [], [f"{name} is packed as gzip, which cannot be opened here. Please unpack it first."]
    if b[:2] != b"PK" or not deep: return [(name, b)], []
    files, wrong = [], []
    try:
        with zipfile.ZipFile(io.BytesIO(b)) as z:
            for i in z.infolist():
                if i.is_dir() or i.file_size > MOST: continue
                try: inside = z.read(i)
                except (RuntimeError, NotImplementedError, zipfile.BadZipFile, zlib.error, EOFError):
                    wrong.append(f"{i.filename} in {name} could not be unpacked: the zip is damaged, has a password or is packed in an unusual way."); continue
                f, w = unpack(os.path.basename(i.filename), inside, deep - 1); files += f; wrong += w
    except zipfile.BadZipFile: return [], [f"{name} is a damaged zip. If you downloaded or copied it, that may have been cut short."]
    return files, wrong


def some(l, n=4): return ", ".join(l[:n]) + (f" and {len(l) - n} more" if len(l) > n else "")


def look(files):
    """FILES: [(name, contents)]. Gives {name: contents} of the ROMs that were found, the names of the missing ones, and what to tell the player"""
    found, names, other, unknown, wrong = {}, {}, {}, [], []; before = len(files)
    for name, b in files:
        inside, w = unpack(name, b); wrong += w
        for n, c in inside:
            s = zlib.crc32(c)
            if s in NEEDED: found[NEEDED[s]] = c
            elif s in OTHERS: other.setdefault(OTHERS[s], n)
            elif s not in SPARE: unknown.append(n); names[n.lower()] = c
    missing = [n for n in NEEDED.values() if n not in found]
    if not missing: return found, [], []
    stem = lambda n: re.match(r"[\w-]*", n)[0]
    damaged = [n for n in missing if any(stem(n) == stem(u) for u in names)]
    if other:
        v = next(iter(other)); wrong.append(f"This is the {v} version of the arcade game. The port is made from World, Rev B, which MAME calls smgp. Please add smgp.zip.")
    elif not found:
        if before and not wrong: wrong.append("None of the arcade game's ROMs are in there. The builder needs the arcade version, MAME's smgp.zip. The Mega Drive, Master System and other home versions are different games and do not work.")
    else:
        if damaged: wrong.append(f"{some(damaged)} {'is' if len(damaged) == 1 else 'are'} there but not right: the contents differ from the World, Rev B set, so {'the file is' if len(damaged) == 1 else 'the files are'} damaged or from another version.")
        rest = [n for n in missing if n not in damaged]
        if rest == ["317-0126a.key"]: wrong.append("Only 317-0126a.key is missing. It is the key of the arcade board's encrypted processor, and older sets do not have it. A set for a current MAME does.")
        elif rest: wrong.append(f"{len(rest)} of {len(NEEDED)} files are missing: {some(rest)}.")
    return found, missing, wrong
