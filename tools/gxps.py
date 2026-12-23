"""Collects every distinct shader program in a PSARC archive. Use: python gxps.py build.psa OUT.pickle [image.bin]"""
import sys, struct, zlib, pickle, mmap
f = open(sys.argv[1], "rb"); m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
magic, ver, comp, toc, esz, n, bs, fl = struct.unpack_from(">4sI4sIIIII", m, 0)
print(magic, hex(ver), comp, toc, esz, n, bs, fl)
w = 2 if bs <= 0x10000 else 3 if bs <= 0x1000000 else 4
ents = []
for i in range(n):
    e = m[32 + i * esz:32 + (i + 1) * esz]; ents.append((struct.unpack_from(">I", e, 16)[0], int.from_bytes(e[20:25], "big"), int.from_bytes(e[25:30], "big")))
zt = 32 + n * esz; zs = [int.from_bytes(m[p:p + w], "big") for p in range(zt, toc - w + 1, w)]
def read(i, names=None):
    z, size, off = ents[i]; out = []; got = 0
    while got < size:
        l = zs[z] or bs; d = m[off:off + l]; off += l; z += 1
        if d[:1] == b"\x78" and (l != bs): 
            try: d = zlib.decompress(d)
            except zlib.error: pass
        out.append(d); got += len(d)
    return b"".join(out)
names = read(0).decode("latin1").split("\n"); print(names[:5], len(names))
open(sys.argv[2] + ".names.txt", "w").write("\n".join("%s %d" % (a, e[1]) for a, e in zip(names, ents[1:])))
seen = {}
for i in range(1, n):
    d = read(i); p = 0
    while (p := d.find(b"GXP\0", p)) >= 0:
        size = struct.unpack_from("<I", d, p + 8)[0]
        if d[p + 4] == 1 and 100 < size < 200000: g = d[p:p + size]; seen.setdefault(g, names[i - 1])
        p += 4
for extra in sys.argv[3:]:                                   # further files that hold programs as they are (the game's own program file)
    d = open(extra, "rb").read(); p = 0; k = len(seen)
    while (p := d.find(b"GXP\0", p)) >= 0:
        size = struct.unpack_from("<I", d, p + 8)[0]
        if d[p + 4] == 1 and 100 < size < 200000: seen.setdefault(d[p:p + size], "program")
        p += 4
    print(len(seen) - k, "more in", extra)
print(len(seen), "programs"); pickle.dump(list(seen.items()), open(sys.argv[2], "wb"))
