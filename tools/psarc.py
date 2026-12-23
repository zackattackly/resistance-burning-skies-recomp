"""List or unpack a Sony PSARC archive (zlib). usage: psarc.py FILE [OUTDIR [SUBSTRING]]"""
import os, struct, sys, zlib, collections
f = open(sys.argv[1], "rb")
magic, ver, comp, toc, esz, n, blk, flags = struct.unpack(">4sI4sIIIII", f.read(32))
assert magic == b"PSAR" and comp == b"zlib", (magic, comp)
assert flags & 4 == 0, "encrypted table"
t = f.read(toc - 32)
ent = []
for i in range(n):
    e = t[i * esz:i * esz + esz]
    ent.append((struct.unpack(">I", e[16:20])[0], int.from_bytes(e[20:25], "big"), int.from_bytes(e[25:30], "big")))
w = next(k for k in (2, 3, 4) if 256 ** k >= blk)
z = t[n * esz:]
sizes = [int.from_bytes(z[i:i + w], "big") for i in range(0, len(z) // w * w, w)]
def chunks(e):
    i, left, pos = e
    f.seek(pos)
    while left > 0:
        want = min(blk, left); s = sizes[i] or blk
        d = f.read(s)
        if s != want or d[:1] == b"\x78":
            try: d = zlib.decompress(d)
            except zlib.error:
                if s != want: raise
        assert len(d) == want, (len(d), want)
        yield d
        left -= want; i += 1
names = b"".join(chunks(ent[0])).decode("latin1").replace("\r", "").split("\n")
names = names[:n - 1]
print(f"version {ver:#x}, {n - 1} files, {sum(e[1] for e in ent[1:]) / 2**30:.2f} GB unpacked, block {blk}")
if len(sys.argv) < 3:
    c = collections.Counter(); s = collections.Counter()
    for nm, e in zip(names, ent[1:]):
        x = os.path.splitext(nm)[1].lower(); c[x] += 1; s[x] += e[1]
    for x, k in s.most_common(40): print(f"  {x or '(none)':14} {c[x]:6} files {k / 2**20:9.1f} MB")
    print("top folders:", collections.Counter("/".join(x.strip("/").split("/")[:2]) for x in names).most_common(40))
    for nm, e in list(zip(names, ent[1:]))[::max(1, n // 40)]: print("  ", e[1], nm)
else:
    root = os.path.abspath(sys.argv[2]); sub = sys.argv[3] if len(sys.argv) > 3 else ""; k = 0
    for nm, e in zip(names, ent[1:]):
        if sub not in nm: continue
        p = os.path.abspath(os.path.join(root, nm.lstrip("/\\")))
        assert p.startswith(root + os.sep), "unsafe name " + nm
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "wb") as o:
            for d in chunks(e): o.write(d)
        k += 1
    print("unpacked", k, "files")
