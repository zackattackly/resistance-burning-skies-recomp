"""Turn the game's own SELF files (eboot.bin, *.suprx) into plain ELFs for Ghidra / the recompiler.

usage: self2elf.py LICENSE.rif SCE_UTILS.CPP IN OUT [IN OUT ...]
LICENSE is the one saved by the owner's Vita. The format constants are read from Vita3K's source file.
"""
import re, struct, subprocess, sys, zlib

OPENSSL = r"C:\Program Files\Git\usr\bin\openssl.exe"


def aes(mode, key, iv, data):
    r = subprocess.run([OPENSSL, "enc", "-d", "-" + mode, "-K", key.hex(), "-iv", iv.hex(), "-nopad"],
                       input=data, capture_output=True)
    if r.returncode or len(r.stdout) != len(data):
        raise RuntimeError("openssl: " + r.stderr.decode(errors="replace"))
    return r.stdout


def load_table(path):
    src = open(path, encoding="utf-8").read()
    src = src[src.index("case 1:"):]
    pat = re.compile(r'register_keys\(\s*KeyType::(\w+),\s*SceType::(\w+),\s*(\w+),\s*"([0-9A-Fa-f]+)",\s*"([0-9A-Fa-f]+)"'
                     r',\s*(0x[0-9A-Fa-f]+),\s*(0x[0-9A-Fa-f]+),\s*SelfType::(\w+)\)')
    return [(m[1], m[2], int(m[3], 0), bytes.fromhex(m[4]), bytes.fromhex(m[5]), int(m[6], 16), int(m[7], 16), m[8])
            for m in pat.finditer(src)]


def find(table, kind, rev, sysver):
    for k, t, r, key, iv, lo, hi, st in table:
        if (k, t, r, st) == (kind, "SELF", rev, "APP") and lo <= sysver <= hi:
            return key, iv
    raise RuntimeError(f"no {kind} entry for revision {rev}, system version {sysver:#x}")


def convert(b, klic, table):
    magic, ver, plat, rev, typ, meta, hlen, dlen = struct.unpack_from("<4sIBBHIQQ", b, 0)
    assert magic == b"SCE\0" and ver == 3 and typ == 1, "not a SELF"
    _, _, _, appinfo, elfo, phdro, _, sego, _, _, _ = struct.unpack_from("<11Q", b, 32)
    _, _, selftype, sysver = struct.unpack_from("<QIIQ", b, appinfo)
    assert selftype == 8, f"self type {selftype} is not an application"
    phnum = struct.unpack_from("<H", b, elfo + 44)[0]
    phdrs = [list(struct.unpack_from("<8I", b, phdro + 32 * i)) for i in range(phnum)]
    segs = [struct.unpack_from("<QQIIII", b, sego + 32 * i) for i in range(phnum)]

    dat = b[meta + 48:hlen]
    npk, npiv = find(table, "NPDRM", 1 if rev >= 2 else 0, sysver)
    pre = aes("aes-128-cbc", npk, npiv, klic)
    step = aes("aes-128-cbc", pre, npiv, dat[:64])
    mk, miv = find(table, "METADATA", rev, sysver)
    info = aes("aes-256-cbc", mk, miv, step)
    if any(info[16:32]) or any(info[48:64]):
        raise RuntimeError("the license does not open this file")
    rest = dat[64:]
    rest = rest[:len(rest) // 16 * 16]
    m = aes("aes-128-cbc", info[:16], info[32:48], rest)
    nsec, nkey = struct.unpack_from("<II", m, 12)
    base = 32 + nsec * 48
    vault = [m[base + 16 * i:base + 16 * i + 16] for i in range(nkey)]
    keys = {}
    for i in range(nsec):
        _, _, _, idx, _, _, enc, ki, ii, _ = struct.unpack_from("<QQIIIIIIII", m, 32 + 48 * i)
        if enc == 3:
            keys[idx] = (vault[ki], vault[ii])

    eh = bytearray(b[elfo:elfo + 52])
    struct.pack_into("<I", eh, 28, 52)            # program headers right after the ELF header
    struct.pack_into("<I", eh, 32, 0)             # no section headers
    struct.pack_into("<HHH", eh, 46, 0, 0, 0)
    out = bytearray(eh) + b"".join(struct.pack("<8I", *p) for p in phdrs)
    for i, (p, (off, size, comp, _, plain, _)) in enumerate(zip(phdrs, segs)):
        if not p[4]:
            continue
        d = b[off:off + size]
        if plain == 1:
            d = aes("aes-128-ctr", *keys[i], d)
        if comp == 2:
            d = zlib.decompress(d)
        if len(d) != p[4]:
            raise RuntimeError(f"segment {i}: {len(d)} bytes, expected {p[4]}")
        if len(out) < p[1] + len(d):
            out.extend(bytes(p[1] + len(d) - len(out)))
        out[p[1]:p[1] + len(d)] = d
        print(f"    segment {i}: type {p[0]:#x} address {p[2]:#010x} file {p[4]:#x} memory {p[5]:#x} flags {p[6]}")
    return bytes(out)


lic = open(sys.argv[1], "rb").read()
tab = load_table(sys.argv[2])
bad = 0
for src, dst in zip(sys.argv[3::2], sys.argv[4::2]):
    print(src)
    try:
        open(dst, "wb").write(convert(open(src, "rb").read(), lic[0x50:0x60], tab))
        print("    ->", dst)
    except Exception as e:
        bad += 1
        print("    FAILED:", e)
sys.exit(1 if bad else 0)
