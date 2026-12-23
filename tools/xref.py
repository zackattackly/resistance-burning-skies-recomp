"""Who uses an address, and what a function uses.  python xref.py ADDR...   functions that build / load that address
                                                    python xref.py -f FUNC  strings, calls and Sony functions of a function"""
import pickle, sys, struct, re, bisect, os
m = pickle.load(open(r"C:\ResistanceRecomp\elf\map.pickle", "rb")); I = m["insns"]; F = sorted(m["funcs"]); C = r"C:\ResistanceRecomp\elf\xref.pickle"
d = open(r"C:\ResistanceRecomp\elf\image.bin", "rb").read(); segs = [struct.unpack_from("<4I", d, 8 + 16 * i) for i in range(struct.unpack_from("<I", d, 4)[0])]
def off(a): return next((o + a - v for v, f, ms, o in segs if v <= a < v + f), None)
def u32(a): o = off(a); return struct.unpack_from("<I", d, o)[0] if o is not None else 0
def st(a):
    o = off(a)
    if o is None: return None
    e = d.find(b"\0", o, o + 200); s = d[o:e] if e > o else b""; return s.decode("latin1") if len(s) > 2 and all(32 <= c < 127 or c == 10 for c in s) else None
def func(a): return F[bisect.bisect_right(F, a) - 1]
def build():
    X = {}; lo = {}
    for a in sorted(I):
        s, mn, o, c = I[a]; p = o.split(", ")
        if mn in ("movw",) and len(p) == 2: lo[p[0]] = (int(p[1].lstrip("#"), 0), a)
        elif mn == "movt" and p[0] in lo and a - lo[p[0]][1] < 80: X.setdefault(int(p[1].lstrip("#"), 0) << 16 | lo[p[0]][0], []).append(a)
        elif mn in ("bl", "blx", "b", "b.w") and o[:1] == "#": X.setdefault(int(o[1:], 16) & ~1, []).append(a)
    for v, f, ms, o in segs[:2]:
        for k in range(0, f & ~3, 4):
            w = struct.unpack_from("<I", d, o + k)[0]
            if 0x81000000 <= w < 0x82100000: X.setdefault(w, []).append(v + k); 
            if w & 1 and (w & ~1) in m["funcs"]: X.setdefault(w & ~1, []).append(v + k)
    pickle.dump(X, open(C, "wb")); return X
if __name__ == "__main__":
    X = pickle.load(open(C, "rb")) if os.path.exists(C) else build()
    if sys.argv[1] == "-f":
        for x in sys.argv[2:]:
            a = int(x, 16); e = m["funcs"][a]; print("%x-%x" % (a, e)); inv = {}
            for k, v in X.items():
                for r in v:
                    if a <= r < e: inv[r] = k
            for r in sorted(inv):
                k = inv[r]; n = m["imports"].get(k); print("  %x %s %x %s" % (r, I[r][1] if r in I else "", k, n[0] + " " + str(n[1]) if n else repr(st(k) or "")))
    else:
        for x in sys.argv[1:]:
            a = int(x, 16); print("%x %s" % (a, st(a) or ""), ["%x in %x" % (r, func(r)) if r in I else "data %x" % r for r in X.get(a, [])][:30])
