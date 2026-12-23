"""Place the game's program and its own libraries at fixed addresses, like the Vita's loader would.

usage: link.py ELFDIR OUT.pickle IMAGE.bin
Output pickle: {mods: [...], exports, host imports}; IMAGE.bin: 'RBIM', count, then (address, file size, memory size, data offset), data.
"""
import pickle, re, struct, sys
d, out, image = sys.argv[1:4]
import os
NAMES = {int(b, 16): a for a, b in (x.split() for x in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "nids.txt")))}      # the system functions this game imports
PLACE = [("eboot_updated", None), ("libc", 0x83000000), ("libfios2", 0x83100000), ("libult", 0x83200000)]

class Mod:
    def __init__(s, name, base):
        b = open(rf"{d}\{name}.elf", "rb").read(); s.name = name
        entry, po = struct.unpack_from("<II", b, 24); n, = struct.unpack_from("<H", b, 44)
        ph = [struct.unpack_from("<8I", b, po + 32 * i) for i in range(n)]
        s.old = [(p[2], p[5]) for p in ph[:2]]
        s.seg = [bytearray(b[p[1]:p[1] + p[4]]) for p in ph[:2]]; s.mem = [ph[0][5], ph[1][5]]
        s.base = [ph[0][2], ph[1][2]] if base is None else [base, base + (ph[0][5] + 0xFFFF & ~0xFFFF)]
        s.rel = b"".join(b[p[1]:p[1] + p[4]] for p in ph if p[0] == 0x60000000)
        s.relparts = [b[p[1]:p[1] + p[4]] for p in ph if p[0] == 0x60000000]
        s.ptrs = set(); s.relocated = 0
        for r in s.relparts: s.reloc(r)
        s.mi = entry & 0x3FFFFFFF; s.hdr = struct.unpack_from("<14I", s.seg[0], s.mi + 0x24)
        s.start = s.base[0] + s.hdr[8]; s.stop = s.base[0] + s.hdr[9] if s.hdr[9] != 0xFFFFFFFF else 0
        s.tables()
    def at(s, a):
        for k in (0, 1):
            if s.base[k] <= a < s.base[k] + len(s.seg[k]): return s.seg[k], a - s.base[k]
        raise ValueError(hex(a))
    def r32(s, a): m, o = s.at(a); return struct.unpack_from("<I", m, o)[0]
    def cstr(s, a): m, o = s.at(a); return m[o:m.index(0, o)].decode() if a else ""
    def put(s, p, code, v):
        """One relocation: value v (symbol + addend) into place p."""
        m, o = s.at(p); s.relocated += 1
        if code in (0, 40, 255): return
        if code in (2, 38): struct.pack_into("<I", m, o, v & 0xFFFFFFFF); s.ptrs.add(v & 0xFFFFFFFF)
        elif code in (3, 41): struct.pack_into("<I", m, o, v - p & 0xFFFFFFFF)
        elif code == 42: struct.pack_into("<I", m, o, v - p & 0x7FFFFFFF)
        elif code in (28, 29):
            w, = struct.unpack_from("<I", m, o); struct.pack_into("<I", m, o, w & 0xFF000000 | (v - p >> 2) & 0xFFFFFF)
        elif code == 10:
            x = v - p; a, b = struct.unpack_from("<HH", m, o); S = x >> 24 & 1; j1 = S ^ (~x >> 23 & 1); j2 = S ^ (~x >> 22 & 1)
            struct.pack_into("<HH", m, o, a & 0xF800 | S << 10 | x >> 12 & 0x3FF, b & 0xD000 | j1 << 13 | j2 << 11 | x >> 1 & 0x7FF)
        elif code in (43, 44):
            x = v >> 16 & 0xFFFF if code == 44 else v & 0xFFFF; w, = struct.unpack_from("<I", m, o)
            struct.pack_into("<I", m, o, w & 0xFFF0F000 | (x >> 12) << 16 | x & 0xFFF)
            if code == 43: s.ptrs.add(v & 0xFFFFFFFF)
        elif code in (47, 48):
            x = v >> 16 & 0xFFFF if code == 48 else v & 0xFFFF; a, b = struct.unpack_from("<HH", m, o)
            struct.pack_into("<HH", m, o, a & 0xFBF0 | (x >> 11 & 1) << 10 | x >> 12, b & 0x8F00 | (x >> 8 & 7) << 12 | x & 0xFF)
            if code == 47: s.ptrs.add(v & 0xFFFFFFFF)
        else: raise ValueError(f"relocation code {code}")
    def reloc(s, r):
        i = 0; addr = off = pseg = sa = add = t = t2 = 0
        SB = lambda k: 0 if k == 15 else s.base[k]
        def auto(p):
            nonlocal sa
            v = s.r32(p); hit = None
            for k, (va, n) in enumerate(s.old):
                if va <= v < va + n: hit = k
            if hit is None: raise ValueError(f"relocation of {v:#x} at {p:#x}")
            sa = s.base[hit]; s.put(p, 2, sa + v - s.old[hit][0])
        while i + 4 <= len(r):
            w, = struct.unpack_from("<I", r, i); f = w & 15
            if f == 0:
                a, o = struct.unpack_from("<II", r, i + 4); i += 12; sa = SB(w >> 4 & 15); t = w >> 8 & 255; pseg = w >> 16 & 15; t2 = w >> 20 & 255; ds = w >> 28
                addr, off, add = s.base[pseg], o, a; s.put(addr + off, t, sa + a)
                if t2: s.put(addr + off + ds * 2, t2, sa + a)
            elif f == 1:
                x, = struct.unpack_from("<I", r, i + 4); i += 8; sa = SB(w >> 4 & 15); t = w >> 8 & 255; t2 = 0; pseg = w >> 16 & 15
                addr, off, add = s.base[pseg], w >> 20 | (x & 0x3FF) << 12, x >> 10; s.put(addr + off, t, sa + add)
            elif f == 2:
                add, = struct.unpack_from("<I", r, i + 4); i += 8; sa = SB(w >> 4 & 15); t = w >> 8 & 255; t2 = 0; off += w >> 16; s.put(addr + off, t, sa + add)
            elif f == 3:
                add = struct.unpack_from("<I", r, i + 4)[0] & 0x3FFFFF; i += 8; sa = SB(w >> 4 & 15); t, t2 = (47, 48) if w >> 8 & 1 else (43, 44)
                off += w >> 9 & 0x3FFFF; s.put(addr + off, t, sa + add); s.put(addr + off + (w >> 27), t2, sa + add)
            elif f == 4:
                i += 4; off += w >> 4 & 0x7FFFFF; s.put(addr + off, t, sa + add); s.put(addr + off + (w >> 27), t2, sa + add)
            elif f == 5:
                i += 4
                for d1, d2 in ((w >> 4 & 0x1FF, w >> 13 & 31), (w >> 18 & 0x1FF, w >> 27)):
                    off += d1; s.put(addr + off, t, sa + add); s.put(addr + off + d2, t2, sa + add)
            elif f == 6: i += 4; off += w >> 4; auto(addr + off); t, t2 = 2, 0
            elif f in (7, 8, 9):
                i += 4; bits = {7: 7, 8: 4, 9: 2}[f]; x = w >> 4
                while True:
                    off += (x & (1 << bits) - 1) * 4; auto(addr + off); x >>= bits
                    if not x: break
                t, t2 = 2, 0
            else: raise ValueError(f"relocation format {f} at {i}")
    def tables(s):
        s.exports, s.special, s.imports, s.impvars = {}, {}, {}, {}; B = s.base[0]; o = s.hdr[0]
        while o < s.hdr[1]:
            sz, _, _, nf, nv = struct.unpack_from("<5H", s.seg[0], o); w = struct.unpack_from(f"<{sz // 4}I", s.seg[0], o); o += sz
            for i in range(nf + nv):
                nid, a = s.r32(w[6] + 4 * i), s.r32(w[7] + 4 * i)
                if w[5]: s.exports[(s.cstr(w[5]), nid)] = (a, i >= nf)
                else: s.special[nid] = a
        o = s.hdr[2]
        while o < s.hdr[3]:
            sz, _, _, nf, nv = struct.unpack_from("<5H", s.seg[0], o); w = struct.unpack_from(f"<{sz // 4}I", s.seg[0], o); o += sz
            nm, fn, fe, vn, ve = (w[5], w[7], w[8], w[9], w[10]) if sz == 0x34 else (w[4], w[5], w[6], w[7], w[8])
            for i in range(nf): s.imports[s.r32(fe + 4 * i)] = (s.cstr(nm), s.r32(fn + 4 * i))
            for i in range(nv): s.impvars[s.r32(ve + 4 * i)] = (s.cstr(nm), s.r32(vn + 4 * i))

mods = [Mod(*p) for p in PLACE]
exports = {}
for m in mods: exports.update(m.exports)
for m in mods:                                              # variables shared between modules
    for a, key in m.impvars.items():
        if key not in exports: print("variable not found:", key); continue
        v = exports[key][0]; h = m.r32(a); size = h >> 7 & 0x1FFFF; p = a + 4      # size = number of places
        n = 0
        while n < size:
            w = m.r32(p); f = w & 15; ps = w >> 4 & 15; code = w >> 8 & 255
            if f == 1: place, add, step = m.r32(p + 4), w >> 16, 8
            elif f == 2: place, add, step = m.r32(p + 4), m.r32(p + 8), 12
            else: raise ValueError(f"variable import format {f} word {w:#x} header {h:#x}")
            m.put(m.base[ps] + place, code, v + add); p += step; n += 1
        print(f"  variable {key[0]} {NAMES.get(key[1], hex(key[1]))} = {v:#x}, {n} places")
resolved, host = {}, {}
for m in mods:
    for a, key in m.imports.items():
        if key in exports and not exports[key][1]: resolved[a] = exports[key][0]
        else: host[a] = (key[0], NAMES.get(key[1], f"nid_{key[1]:08X}"))
blobs, head = b"", b""; cnt = 2 * len(mods)
for m in mods:
    for k in (0, 1):
        head += struct.pack("<4I", m.base[k], len(m.seg[k]), m.mem[k], 8 + 16 * cnt + len(blobs)); blobs += bytes(m.seg[k]) + bytes(-len(m.seg[k]) % 16)
open(image, "wb").write(b"RBIM" + struct.pack("<I", cnt) + head + blobs)
pickle.dump(dict(resolved=resolved, host=host, mods=[dict(name=m.name, base=m.base, code=bytes(m.seg[0]), data=bytes(m.seg[1]), mem=m.mem, hdr=m.hdr, mi=m.mi, start=m.start, stop=m.stop, ptrs=m.ptrs,
            fixed=not m.relparts, imports=m.imports, special=m.special, exports={a for a, v in m.exports.values() if not v} | {a for a in m.special.values()})
            for m in mods]), open(out, "wb"))
for m in mods: print(f"{m.name}: text {m.base[0]:#x}+{len(m.seg[0]):#x} data {m.base[1]:#x}+{m.mem[1]:#x} start {m.start:#x} special { {hex(k): hex(v) for k, v in m.special.items()} } tls {m.hdr[5]:#x} {m.hdr[6]:#x} {m.hdr[7]:#x}, {m.relocated} relocations")
print(f"{len(resolved)} imports served by the game's own libraries, {len(host)} stubs = {len(set(host.values()))} functions for Windows")
by = {}
for l, n in sorted(set(host.values())): by.setdefault(l, []).append(n)
for l in ("SceLibKernel", "SceIofilemgr", "SceProcessmgr", "SceSysmem", "SceThreadmgr", "SceFios2", "SceLibc"): print(l, len(by.get(l, [])), " ".join(by.get(l, [])))
