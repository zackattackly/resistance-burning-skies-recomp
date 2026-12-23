"""Name the [read] lines of resistance.log (streamlog.txt) from the archive's table. usage: psarc_names.py build.psa resistance.log"""
import bisect, re, struct, sys, zlib
f = open(sys.argv[1], "rb")
magic, ver, comp, toc, esz, n, blk, flags = struct.unpack(">4sI4sIIIII", f.read(32))
t = f.read(toc - 32)
ent = [(struct.unpack(">I", t[i*esz+16:i*esz+20])[0], int.from_bytes(t[i*esz+20:i*esz+25], "big"), int.from_bytes(t[i*esz+25:i*esz+30], "big")) for i in range(n)]
w = next(k for k in (2, 3, 4) if 256 ** k >= blk); z = t[n * esz:]
sizes = [int.from_bytes(z[i:i + w], "big") for i in range(0, len(z) // w * w, w)]
def data(e):
    i, left, pos = e; f.seek(pos); out = b""
    while left > 0:
        want = min(blk, left); s = sizes[i] or blk; d = f.read(s)
        if s != want or d[:1] == b"\x78":
            try: d = zlib.decompress(d)
            except zlib.error: pass
        out += d; left -= want; i += 1
    return out
names = ["(name table)"] + data(ent[0]).decode("latin1").replace("\r", "").split("\n")[:n - 1]
order = sorted(range(n), key=lambda i: ent[i][2]); starts = [ent[i][2] for i in order]
for line in open(sys.argv[2], encoding="latin1"):
    m = re.search(r"\[read\] at (\d+) ms: offset ([0-9a-f]+) size (\d+) in (\d+) reads, (\d+) ms", line)
    if not m: continue
    off = int(m[2], 16); k = bisect.bisect_right(starts, off) - 1; i = order[k] if k >= 0 else 0
    print(f"{int(m[1]) / 1000:9.1f} s  {int(m[3]):9} bytes {m[5]:>4} ms  {names[i]}")
